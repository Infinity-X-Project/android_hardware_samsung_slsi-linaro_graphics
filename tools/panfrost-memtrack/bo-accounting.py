#!/usr/bin/env python3
"""Reconcile observed Panfrost BO shares from one captured PID/fdinfo tree.

This is a diagnostic, NOT Memtrack PSS. Missing processes, fd transfers,
CPU mapping history, external DMA-BUFs and concurrent mutations limit coverage.
"""
import argparse
import json
import re
from collections import defaultdict, Counter
from fractions import Fraction
from pathlib import Path

MAX_BYTES = 256 * 1024
MAX_OBJECTS = 1024
MAX_FILES = 32768
MAX_ROWS = 262144
U64 = (1 << 64) - 1


def numbers(value, count):
    fields = value.split()
    if len(fields) != count or any(not re.fullmatch(r'[0-9]{1,20}', x) for x in fields):
        raise ValueError('invalid accounting field')
    values = tuple(map(int, fields))
    if any(x > U64 for x in values):
        raise ValueError('accounting field overflow')
    return values


def parse(text):
    lines = text.splitlines()
    def one(key):
        values = [l[len(key):].strip() for l in lines if l.startswith(key)]
        if len(values) != 1:
            raise ValueError('missing or duplicate ' + key)
        return values[0]
    drivers = [l.split(':', 1)[1].strip() for l in lines if l.startswith('drm-driver:')]
    if 'panfrost' not in drivers:
        if any(l.startswith('panfrost-bo') for l in lines):
            raise ValueError('Panfrost records without matching driver')
        return None
    if drivers != ['panfrost']:
        raise ValueError('ambiguous driver')
    cid, = numbers(one('drm-client-id:'), 1)
    if not cid:
        raise ValueError('invalid client id')
    version, = numbers(one('panfrost-bo-version:'), 1)
    if version not in (1, 2):
        raise ValueError('unsupported schema')
    rows = {}
    raw = [l.split(':', 1)[1] for l in lines if l.startswith('panfrost-bo:')]
    if len(raw) > MAX_OBJECTS or numbers(one('panfrost-bo-end:'), 2) != (len(raw), 1):
        raise ValueError('truncated inventory')
    multiplicity = Counter()
    for line in raw:
        vals = numbers(line, 5 if version == 1 else 6)
        oid, size, resident, handles, flags = vals[:5]
        vmas = vals[5] if version == 2 else None
        if not oid or not size or resident > size or not handles or flags > 7:
            raise ValueError('invalid object record')
        if vmas and (not flags & 2 or flags & 4):
            raise ValueError('inconsistent native VMA count')
        row = (size, resident, handles, flags, vmas)
        if oid in rows and (version == 1 or rows[oid] != row):
            raise ValueError('inconsistent duplicate object in client')
        rows[oid] = row
        multiplicity[oid] += 1
        if multiplicity[oid] > handles:
            raise ValueError('handle multiplicity exceeds total')
    return cid, {oid: (*row, multiplicity[oid]) for oid, row in rows.items()}


def reconcile(observations):
    clients = {}
    owners = defaultdict(set)
    objects = defaultdict(dict)
    for pid, cid, rows in observations:
        if cid in clients and clients[cid] != rows:
            raise ValueError('client changed between observations: ' + str(cid))
        clients[cid] = rows
        owners[cid].add(pid)
    for cid, rows in clients.items():
        for oid, row in rows.items():
            objects[oid][cid] = row
    totals = defaultdict(Fraction)
    excluded = defaultdict(int)
    excluded_resident = defaultdict(int)
    eligible = 0
    eligible_resident = 0
    vma_objects = Counter()
    for oid, per_client in objects.items():
        vals = {row[:-1] for row in per_client.values()}
        if len(vals) != 1:
            excluded['inconsistent_object'] += 1
            continue
        size, resident, handles, flags, vmas = vals.pop()
        if flags & 2:
            vma_objects['unknown' if vmas is None or flags & 4 else
                        'active' if vmas else 'no_active_native_vma'] += 1
        if flags:
            # Exported/imported allocations can belong to GRAPHICS or OTHER;
            # CPU mapped allocations need exact overlap accounting.
            excluded['external_or_cpu_mapping_history'] += 1
            excluded_resident['external_or_cpu_mapping_history'] += resident
            continue
        if handles != sum(row[-1] for row in per_client.values()):
            excluded['missing_or_duplicate_handles'] += 1
            excluded_resident['missing_or_duplicate_handles'] += resident
            continue
        pids = set().union(*(owners[cid] for cid in per_client))
        for pid in pids:
            totals[pid] += Fraction(resident, len(pids))
        eligible += 1
        eligible_resident += resident
    if sum(totals.values(), Fraction(0)) != eligible_resident:
        raise ValueError('observed share conservation failure')
    return {'eligible_objects': eligible, 'eligible_resident_bytes': eligible_resident,
            'excluded_object_counts': dict(excluded),
            'excluded_observed_resident_bytes': dict(excluded_resident),
            'inconsistent_objects_have_no_resident_estimate': True,
            'observed_share_bytes': {str(p): {'numerator': x.numerator, 'denominator': x.denominator}
                                     for p, x in sorted(totals.items())},
            'cpu_mapping_history_objects': dict(vma_objects),
            'scope': 'diagnostic observed-holder shares only; not authoritative Android PSS',
            'complete_process_coverage_proven': False}


def scan(root):
    observations = []
    files = rows = 0
    for pid in sorted(root.iterdir()):
        if not re.fullmatch(r'[1-9][0-9]{0,9}', pid.name):
            continue
        for fd in sorted((pid / 'fdinfo').iterdir()):
            if not re.fullmatch(r'[0-9]+', fd.name):
                continue
            files += 1
            if files > MAX_FILES:
                raise ValueError('capture file limit exceeded')
            with fd.open('rb') as f:
                data = f.read(MAX_BYTES + 1)
            if len(data) > MAX_BYTES:
                raise ValueError('fdinfo size limit exceeded')
            if not data.endswith(b'\n'):
                raise ValueError('unterminated fdinfo capture')
            relevant = [l for l in data.splitlines() if l.startswith((b'drm-driver:', b'drm-client-id:', b'panfrost-bo'))]
            record = parse(b'\n'.join(relevant).decode('ascii', errors='strict'))
            if record is not None:
                cid, obj = record
                rows += sum(row[-1] for row in obj.values())
                if rows > MAX_ROWS:
                    raise ValueError('capture object limit exceeded')
                observations.append((int(pid.name), cid, obj))
    if not observations:
        raise ValueError('no Panfrost observations')
    return reconcile(observations)


if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('capture', type=Path, help='directory containing PID/fdinfo/FD files')
    a = p.parse_args()
    try:
        print(json.dumps(scan(a.capture), indent=2, sort_keys=True))
    except (OSError, ValueError) as exc:
        p.exit(1, str(exc) + '\n')
