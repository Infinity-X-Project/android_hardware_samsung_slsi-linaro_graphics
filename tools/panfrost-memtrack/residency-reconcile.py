#!/usr/bin/env python3
"""Reconcile two offline Panfrost captures; diagnostic only, never HAL PSS.

Each capture contains boot_id, PID/stat, PID/fdinfo/FD. Capture both passes
independently on the same boot. Equality rejects observed changes but cannot
prove an atomic snapshot, hidden file tables, SCM_RIGHTS or VMA-only holders.
"""
import argparse
import importlib.util
import json
import re
from collections import Counter, defaultdict
from fractions import Fraction
from pathlib import Path

spec = importlib.util.spec_from_file_location('import_reconcile', Path(__file__).with_name('import-reconcile.py'))
imp = importlib.util.module_from_spec(spec)
spec.loader.exec_module(imp)
bo = imp.bo


def parse(text):
    row = imp.parse_fd(text)
    backing, export = {}, None
    counts = Counter()
    for line in text.splitlines():
        if line.startswith('panfrost-bo-backing:'):
            oid, pages, unit = bo.numbers(line.partition(':')[2], 3)
            if not row or row[0] != 'drm' or oid not in row[3] or row[3][oid][3] & 4:
                raise ValueError('backing row without native GEM object')
            if unit not in (4096, 16384, 65536) or pages > bo.U64 // unit:
                raise ValueError('invalid backing page count')
            value = (pages, unit)
            if oid in backing and backing[oid] != value:
                raise ValueError('native backing changed during enumeration')
            backing[oid] = value
            counts[oid] += 1
        elif line.startswith('panfrost-export-bo:'):
            oid, size = bo.numbers(line.partition(':')[2], 2)
            if export is not None or not oid or not row or row[0] != 'dmabuf' or row[3] != 'panfrost' or size != row[2]:
                raise ValueError('invalid native export identity')
            export = (oid, size)
    if row and row[0] == 'drm':
        for oid, obj in row[3].items():
            if not obj[3] & 4 and counts[oid] != obj[-1]:
                raise ValueError('missing or duplicate backing samples; use Batch 20 kernel')
    if row and row[0] == 'dmabuf' and row[3] == 'panfrost' and export is None:
        raise ValueError('native export identity absent')
    return (row, backing, export) if row is not None else None


def process_identity(text, pid):
    # comm may contain spaces, parentheses, or newlines. The last ')' ends it.
    end = text.rfind(')')
    if end < 0 or not text.startswith(str(pid) + ' ('):
        raise ValueError('invalid proc stat identity')
    fields = text[end + 1:].split()
    if len(fields) < 20 or not re.fullmatch(r'[0-9]{1,20}', fields[19]):
        raise ValueError('missing starttime')
    start = int(fields[19])
    if start > bo.U64:
        raise ValueError('starttime overflow')
    return start


def read(path, limit):
    if path.is_symlink() or not path.is_file():
        raise ValueError('not a regular capture file: ' + str(path))
    with path.open('rb') as f:
        data = f.read(limit + 1)
    if len(data) > limit or not data.endswith(b'\n'):
        raise ValueError('oversized or incomplete capture: ' + str(path))
    return data


def scan(root):
    boot = read(root / 'boot_id', 128).decode('ascii').strip()
    if not re.fullmatch(r'[0-9a-f]{8}(?:-[0-9a-f]{4}){3}-[0-9a-f]{12}', boot):
        raise ValueError('invalid boot ID')
    processes, records = {}, {}
    count = total = rows = 0
    for p in sorted(root.iterdir()):
        if not re.fullmatch(r'[1-9][0-9]{0,9}', p.name):
            continue
        if p.is_symlink() or not p.is_dir():
            raise ValueError('invalid process directory')
        pid = int(p.name)
        processes[pid] = process_identity(read(p / 'stat', 8192).decode('utf-8', errors='replace'), pid)
        if len(processes) > bo.MAX_FILES:
            raise ValueError('process limit exceeded')
        fdinfo = p / 'fdinfo'
        if fdinfo.is_symlink() or not fdinfo.is_dir():
            raise ValueError('missing fdinfo directory')
        for fd in sorted(fdinfo.iterdir()):
            if not re.fullmatch(r'[0-9]{1,10}', fd.name):
                raise ValueError('invalid captured descriptor')
            count += 1
            if count > bo.MAX_FILES:
                raise ValueError('descriptor limit exceeded')
            raw = read(fd, bo.MAX_BYTES)
            total += len(raw)
            if total > 128 * 1024 * 1024:
                raise ValueError('capture byte limit exceeded')
            # Ignore arbitrary names/labels; retain only the numeric schema.
            relevant = [l for l in raw.splitlines() if l.startswith((b'drm-driver:', b'drm-client-id:', b'panfrost-bo', b'panfrost-export-bo:', b'exp_name:', b'ino:', b'size:'))]
            item = parse(b'\n'.join(relevant).decode('ascii'))
            if item and item[0][0] == 'drm':
                rows += sum(o[-1] for o in item[0][3].values())
                if rows > bo.MAX_ROWS:
                    raise ValueError('object limit exceeded')
            # Record unrelated descriptor presence too, not its content.
            records[(pid, int(fd.name))] = item
    if not any(item and item[0][0] == 'drm' for item in records.values()):
        raise ValueError('no Panfrost client observations')
    return boot, processes, records


def reconcile(records):
    clients, owners, native, exports = {}, defaultdict(set), {}, {}
    observed = []
    for (pid, _), item in records.items():
        if item is None:
            continue
        row, backing, export = item
        observed.append((pid, row))
        if row[0] == 'drm':
            _, cid, _, inventory = row
            if cid in clients and clients[cid] != (row, backing):
                raise ValueError('client changed across descriptor observations')
            clients[cid] = (row, backing)
            owners[cid].add(pid)
            for oid, sample in backing.items():
                obj = inventory[oid]
                entry = native.setdefault(oid, {'record': obj[:-1], 'sample': sample, 'clients': {}})
                if entry['record'] != obj[:-1] or entry['sample'] != sample:
                    raise ValueError('native backing changed across clients')
                entry['clients'][cid] = obj[-1]
        elif export:
            oid, size = export
            inode = row[1]
            entry = exports.setdefault(inode, {'bo_id': oid, 'size': size, 'pids': set()})
            if (entry['bo_id'], entry['size']) != export:
                raise ValueError('export identity changed')
            entry['pids'].add(pid)
    imports = imp.reconcile(observed)
    for inode, entry in exports.items():
        entry['pids'] = sorted(entry['pids'])
        obj = native.get(entry['bo_id'])
        if obj and (not obj['record'][3] & 1 or obj['record'][0] != entry['size']):
            raise ValueError('export disagrees with native GEM inventory')
        link = imports['imported_backings'].get(str(inode))
        if link and link['size'] != entry['size']:
            raise ValueError('export/import size mismatch')
    shares = defaultdict(Fraction)
    excluded = Counter()
    eligible = 0
    details = {}
    for oid, obj in sorted(native.items()):
        size, pinned, handles, flags, vmas = obj['record']
        pages, unit = obj['sample']
        resident = pages * unit
        pids = set().union(*(owners[c] for c in obj['clients']))
        if flags:
            reason = 'external_or_cpu_mapping_history'
        elif handles != sum(obj['clients'].values()):
            reason = 'unobserved_handles'
        elif resident > size or pinned > resident:
            reason = 'sample_outside_logical_or_pinned_bounds'
        else:
            reason = None
            eligible += resident
            for pid in pids:
                shares[pid] += Fraction(resident, len(pids))
        if reason:
            excluded[reason] += 1
        details[str(oid)] = {'logical_bytes': size, 'sampled_native_cache_bytes': resident,
                             'observed_holder_pids': sorted(pids), 'exclusion': reason,
                             'cpu_mapping_history': bool(flags & 2), 'native_vmas': vmas}
    if sum(shares.values(), Fraction()) != eligible:
        raise ValueError('share conservation failure')
    return {'native_objects': details, 'exports': {str(k): v for k, v in sorted(exports.items())},
            'imports': imports, 'eligible_observed_native_bytes': eligible,
            'excluded_counts': dict(excluded),
            'observed_native_shares': {str(pid): {'numerator': x.numerator, 'denominator': x.denominator}
                                       for pid, x in sorted(shares.items())},
            'atomic_snapshot_proven': False, 'complete_process_coverage_proven': False,
            'cpu_resident_overlap_proven': False, 'authoritative_pss': False,
            'scope': 'sampled native backing and observed holder shares only; no HAL publication'}


def compare(first, second):
    if first.resolve() == second.resolve():
        raise ValueError('two independent capture directories required')
    a, b = scan(first), scan(second)
    if a != b:
        raise ValueError('capture changed: boot, process identity, descriptors or accounting rows')
    result = reconcile(a[2])
    result['matching_observations'] = True
    return result


if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('first', type=Path)
    p.add_argument('second', type=Path)
    a = p.parse_args()
    try:
        print(json.dumps(compare(a.first, a.second), indent=2, sort_keys=True))
    except (OSError, ValueError) as exc:
        p.exit(1, str(exc) + '\n')
