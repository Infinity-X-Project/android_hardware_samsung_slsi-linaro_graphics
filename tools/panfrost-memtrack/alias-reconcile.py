#!/usr/bin/env python3
"""Offline union of verified native BO-relative page runs, never HAL PSS."""
import argparse
from collections import defaultdict
import importlib.util
import json
from pathlib import Path

spec = importlib.util.spec_from_file_location('mapping', Path(__file__).with_name('mapping-reconcile.py'))
m = importlib.util.module_from_spec(spec)
spec.loader.exec_module(m)
MAX_RUNS = 262144


def union_count(ranges):
    """Half-open intervals; no per-page allocations."""
    total = end = 0
    for start, stop in sorted(ranges):
        if stop > end:
            total += stop - max(start, end)
            end = stop
    return total


def reconcile(maps, records):
    base = m.reconcile({pid: tuple(row[:-1] for row in rows)
                        for pid, rows in maps.items()}, records)
    objects = defaultdict(lambda: defaultdict(lambda: [[], []]))
    total_runs = 0
    units = {}
    for pid, rows in maps.items():
        for _, _, oid, size, pages, unit, present, normal, runs in rows:
            total_runs += len(runs)
            if total_runs > MAX_RUNS:
                raise ValueError('backing run limit exceeded')
            if units.setdefault(str(oid), unit) != unit:
                raise ValueError('page unit mismatch')
            pair = objects[str(oid)][str(pid)]
            for index, count, kind in runs:
                pair[kind].append((index, index + count))
    result = {}
    for oid, holders in objects.items():
        backing = base['native_vma_observations'][oid]['sampled_native_cache_bytes']
        # All VMA page units for this object must agree, even if the sampled
        # byte counts agree. No cross-object physical alias inference.
        unit = units[oid]
        all_special, all_normal = [], []
        by_pid = {}
        for pid, (special, normal) in holders.items():
            special_count = union_count(special)
            normal_count = union_count(normal)
            unique = union_count(special + normal)
            by_pid[pid] = {
                'unique_observed_backing_bytes': unique * unit,
                'special_present_backing_bytes': special_count * unit,
                'normal_present_backing_bytes': normal_count * unit,
                'observed_in_both_mapping_kinds_bytes': (special_count + normal_count - unique) * unit,
            }
            all_special.extend(special)
            all_normal.extend(normal)
        unique = union_count(all_special + all_normal) * unit
        if unique > backing:
            raise ValueError('unique present backing exceeds sampled residency')
        normal = union_count(all_normal) * unit
        result[oid] = {
            'processes': by_pid,
            'unique_observed_backing_bytes': unique,
            'normal_present_backing_bytes': normal,
            'special_only_observed_backing_bytes': unique - normal,
            'sampled_native_cache_bytes': backing,
            'sampled_cache_not_observed_in_cpu_ptes_bytes': backing - unique,
        }
    base['native_backing_unions'] = result
    base['scope'] = 'verified logical native backing runs in observed VMAs; no authoritative PSS'
    base['authoritative_pss'] = False
    return base


def compare(a, b):
    if a.resolve() == b.resolve():
        raise ValueError('two independent captures required')
    x, y = m.scan(a, with_runs=True), m.scan(b, with_runs=True)
    if x != y:
        raise ValueError('native backing observations changed')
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
