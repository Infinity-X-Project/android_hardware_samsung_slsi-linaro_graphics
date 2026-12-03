#!/usr/bin/env python3
"""Reconcile opt-in native CPU mapping samples with process/thread fdinfo.
Offline only. Per-VMA virtual bytes are not unique physical bytes or PSS.
See README in the delivery package for the required capture structure.
"""
import argparse
import importlib.util
import json
import re
from collections import defaultdict
from pathlib import Path

spec = importlib.util.spec_from_file_location('residency', Path(__file__).with_name('residency-reconcile.py'))
r = importlib.util.module_from_spec(spec)
spec.loader.exec_module(r)

HEADER = re.compile(r'^([0-9a-f]{1,16})-([0-9a-f]{1,16}) [r-][w-][x-][ps] [0-9a-f]+ [0-9a-f]+:[0-9a-f]+ [0-9]+(?:\s.*)?$')
MAX_SMAPS = 16 * 1024 * 1024
MAX_CAPTURE = 256 * 1024 * 1024


def parse_smaps(text, with_runs=False):
    """Return tagged mapping observations; keep addresses only for comparison."""
    rows, header, sample, rss, flags, runs = [], None, None, None, None, None
    last = 0

    def finish():
        if header is None or sample is None:
            if runs is not None:
                raise ValueError('orphan backing runs')
            return
        start, end = header
        version, oid, size, pages, unit, present, normal, complete = sample
        if (version != 1 or not oid or not size or unit not in (4096, 16384, 65536)
                or size % unit or pages > size // unit or present % unit or normal % unit
                or start % unit or end % unit or normal > present
                or present > end - start or end - start > size or present > pages * unit
                or complete != 1 or rss is None or normal > rss or flags is None or 'pf' not in flags):
            raise ValueError('invalid or incomplete native VMA sample')
        row = (start, end, oid, size, pages, unit, present, normal)
        if with_runs:
            if runs is None:
                raise ValueError('missing verified backing runs')
            if (any(index >= size // unit or count > size // unit - index
                    for index, count, _ in runs)
                    or sum(count for _, count, _ in runs) * unit != present
                    or sum(count for _, count, kind in runs if kind) * unit != normal):
                raise ValueError('backing runs disagree with VMA sample')
            row += (runs,)
        rows.append(row)
        if len(rows) > r.bo.MAX_ROWS:
            raise ValueError('too many VMA samples')

    if text and not text.endswith('\n'):
        raise ValueError('incomplete smaps')
    for line in text.splitlines():
        match = HEADER.fullmatch(line)
        if match:
            finish()
            start, end = (int(x, 16) for x in match.groups())
            if start < last or end <= start:
                raise ValueError('overlapping or unordered VMA records')
            last, header = end, (start, end)
            sample = rss = flags = runs = None
        elif line.startswith('DriverPfnmap:'):
            if header is None or sample is not None:
                raise ValueError('orphan or duplicate native VMA row')
            sample = r.bo.numbers(line.partition(':')[2], 8)
        elif with_runs and line.startswith('DriverPfnmapRuns:'):
            if header is None or sample is None or runs is not None:
                raise ValueError('orphan or duplicate backing runs')
            fields = line.partition(':')[2].split()
            if len(fields) < 3 or len(fields) > 51:
                raise ValueError('invalid backing run length')
            values = r.bo.numbers(' '.join(fields), len(fields))
            version, complete, count = values[:3]
            if version != 1 or complete != 1 or count > 16 or len(values) != 3 + 3 * count:
                raise ValueError('unsupported or incomplete backing runs')
            runs = tuple(tuple(values[i:i + 3]) for i in range(3, len(values), 3))
            if any(not n or normal not in (0, 1) for _, n, normal in runs):
                raise ValueError('invalid backing run')
        elif line.startswith('Rss:'):
            match = re.fullmatch(r'Rss:\s+([0-9]{1,20}) kB', line)
            if header is None or not match or rss is not None:
                raise ValueError('invalid smaps RSS')
            rss = int(match[1]) * 1024
            if rss > r.bo.U64:
                raise ValueError('RSS overflow')
        elif line.startswith('VmFlags:'):
            if header is None or flags is not None:
                raise ValueError('invalid smaps flags')
            flags = line.partition(':')[2].split()
    finish()
    return tuple(rows)


def directories(path):
    if path.is_symlink() or not path.is_dir():
        raise ValueError('invalid capture directory: ' + str(path))
    for entry in sorted(path.iterdir()):
        if not re.fullmatch(r'[1-9][0-9]{0,9}', entry.name):
            raise ValueError('unexpected capture directory entry: ' + str(entry))
        if entry.is_symlink() or not entry.is_dir():
            raise ValueError('invalid process/thread directory')
        yield int(entry.name), entry


def scan(root, with_runs=False):
    # All reads are bounded; never access live /proc or follow capture symlinks.
    boot = r.read(root / 'boot_id', 128).decode('ascii').strip()
    if not re.fullmatch(r'[0-9a-f]{8}(?:-[0-9a-f]{4}){3}-[0-9a-f]{12}', boot):
        raise ValueError('invalid boot ID')
    processes, threads, maps, records = {}, {}, {}, {}
    tids = set()
    total = nfiles = nrows = nruns = 0
    for pid, p in directories(root / 'processes'):
        identity = r.process_identity(r.read(p / 'stat', 8192).decode('utf-8', errors='replace'), pid)
        processes[pid] = identity
        if len(processes) > r.bo.MAX_FILES:
            raise ValueError('process limit exceeded')
        smaps = r.read(p / 'smaps', MAX_SMAPS)
        total += len(smaps)
        if total > MAX_CAPTURE:
            raise ValueError('capture byte limit exceeded')
        maps[pid] = parse_smaps(smaps.decode('utf-8', errors='replace'), with_runs)
        if with_runs:
            nruns += sum(len(row[-1]) for row in maps[pid])
            if nruns > r.bo.MAX_ROWS:
                raise ValueError('backing run limit exceeded')
        nrows += len(maps[pid])
        if nrows > r.bo.MAX_ROWS:
            raise ValueError('mapping limit exceeded')
        for tid, t in directories(p / 'task'):
            if tid in tids or len(tids) >= r.bo.MAX_FILES:
                raise ValueError('duplicate or excessive thread inventory')
            tids.add(tid)
            start = r.process_identity(r.read(t / 'stat', 8192).decode('utf-8', errors='replace'), tid)
            if tid == pid and start != identity:
                raise ValueError('leader identity mismatch')
            status = r.read(t / 'status', 65536).decode('utf-8', errors='replace')
            if re.findall(r'^Tgid:\s*([0-9]+)$', status, re.M) != [str(pid)] or re.findall(r'^Pid:\s*([0-9]+)$', status, re.M) != [str(tid)]:
                raise ValueError('thread identity mismatch')
            threads[(pid, tid)] = start
            fdinfo = t / 'fdinfo'
            if fdinfo.is_symlink() or not fdinfo.is_dir():
                raise ValueError('missing thread fdinfo directory')
            for fd in sorted(fdinfo.iterdir()):
                if not re.fullmatch(r'0|[1-9][0-9]{0,9}', fd.name):
                    raise ValueError('invalid descriptor number')
                nfiles += 1
                if nfiles > r.bo.MAX_FILES:
                    raise ValueError('descriptor limit exceeded')
                raw = r.read(fd, r.bo.MAX_BYTES)
                total += len(raw)
                if total > MAX_CAPTURE:
                    raise ValueError('capture byte limit exceeded')
                relevant = [l for l in raw.splitlines() if l.startswith((b'drm-driver:', b'drm-client-id:', b'panfrost-bo', b'panfrost-export-bo:', b'exp_name:', b'ino:', b'size:'))]
                row = r.parse(b'\n'.join(relevant).decode('ascii'))
                if row and row[0][0] == 'drm':
                    nrows += sum(o[-1] for o in row[0][3].values())
                    if nrows > r.bo.MAX_ROWS:
                        raise ValueError('object limit exceeded')
                records[(pid, tid, int(fd.name))] = row
        if (pid, pid) not in threads:
            raise ValueError('missing thread-group leader')
    if not processes or not (any(maps.values()) or any(x and x[0][0] == 'drm' for x in records.values())):
        raise ValueError('no native observations')
    return boot, processes, threads, maps, records


def reconcile(maps, records):
    # Collapse duplicate client views via the existing client-ID reconciliation.
    # Thread records use unique slots but are attributed to their thread group.
    base = r.reconcile({(pid, slot): val for slot, ((pid, _, _), val) in enumerate(sorted(records.items()))})
    native = base['native_objects']
    mapped = {}
    for pid, rows in maps.items():
        for _, _, oid, size, pages, unit, present, normal in rows:
            key = str(oid)
            sample = mapped.setdefault(key, {'logical_bytes': size, 'sampled_native_cache_bytes': pages * unit, 'processes': {}})
            if (sample['logical_bytes'], sample['sampled_native_cache_bytes']) != (size, pages * unit):
                raise ValueError('VMA backing samples disagree')
            known = native.get(key)
            if known and (known['logical_bytes'] != size or known['sampled_native_cache_bytes'] != pages * unit or not known['cpu_mapping_history']):
                raise ValueError('VMA and fdinfo backing samples disagree')
            counts = sample['processes'].setdefault(str(pid), {'vmas': 0, 'present_virtual_bytes': 0, 'normal_present_virtual_bytes': 0})
            counts['vmas'] += 1
            counts['present_virtual_bytes'] += present
            counts['normal_present_virtual_bytes'] += normal
    for key, obj in mapped.items():
        known = native.get(key)
        obj['vma_holder_pids'] = sorted(map(int, obj['processes']))
        holders = known['observed_holder_pids'] if known else []
        obj['observed_holder_pids'] = sorted(set(holders) | set(obj['vma_holder_pids']))
        obj['vma_only_observed_pids'] = sorted(set(obj['vma_holder_pids']) - set(holders))
        if known:
            count = sum(x['vmas'] for x in obj['processes'].values())
            # Shared address spaces may repeat observations under different TGIDs.
            obj['observed_vma_count_matches_driver'] = count == known['native_vmas']
        else:
            obj['observed_vma_count_matches_driver'] = None
    # Never feed these sums into PSS: virtual aliases can double count backing.
    base['native_vma_observations'] = mapped
    base['cpu_mapping_samples_available'] = bool(mapped)
    base['all_thread_file_tables_proven'] = False
    base['authoritative_pss'] = False
    base['scope'] = 'thread-group and native VMA observations; no production HAL publication'
    return base


def compare(a, b):
    if a.resolve() == b.resolve():
        raise ValueError('two independent captures required')
    x, y = scan(a), scan(b)
    if x != y:
        raise ValueError('process/thread/mapping/descriptor observations changed')
    result = reconcile(x[3], x[4])
    result['matching_observations'] = True
    return result


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('first', type=Path)
    parser.add_argument('second', type=Path)
    args = parser.parse_args()
    try:
        print(json.dumps(compare(args.first, args.second), indent=2, sort_keys=True))
    except (OSError, ValueError) as exc:
        parser.exit(1, str(exc) + '\n')
