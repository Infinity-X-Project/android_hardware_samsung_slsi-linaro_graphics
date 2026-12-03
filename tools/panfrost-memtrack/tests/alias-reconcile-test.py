#!/usr/bin/env python3
import importlib.util
from pathlib import Path
spec = importlib.util.spec_from_file_location('alias', Path(__file__).resolve().parents[1] / 'alias-reconcile.py')
a = importlib.util.module_from_spec(spec)
spec.loader.exec_module(a)


def reject(fn):
    try:
        fn()
    except ValueError:
        return
    raise AssertionError('accepted invalid backing observation')


def smap(start, index, kind=0, pages=3, complete=1):
    return (f'{start:x}-{start + 4096:x} rw-s 00000000 00:00 0 /dev/dri/renderD128\n'
            f'Rss: {4 * kind} kB\nDriverPfnmap: 1 8 16384 {pages} 4096 4096 {4096 * kind} 1\n'
            f'DriverPfnmapRuns: 1 {complete} 1 {index} 1 {kind}\nVmFlags: rd wr sh pf\n')


parse = lambda s: a.m.parse_smaps(s, with_runs=True)
first = parse(smap(0x1000, 0) + smap(0x2000, 0) + smap(0x3000, 1, 1))
second = parse(smap(0x1000, 1) + smap(0x2000, 2))
y = a.reconcile({1: first, 2: second}, {})
u = y['native_backing_unions']['8']
assert u['unique_observed_backing_bytes'] == 12288
assert u['normal_present_backing_bytes'] == 4096
assert u['special_only_observed_backing_bytes'] == 8192
assert u['processes']['1']['unique_observed_backing_bytes'] == 8192
assert u['sampled_cache_not_observed_in_cpu_ptes_bytes'] == 0
assert not y['authoritative_pss']
assert a.union_count([(1, 5), (3, 6), (8, 10), (8, 10)]) == 7
reject(lambda: parse(smap(0x1000, 4)))
reject(lambda: parse(smap(0x1000, 0, complete=0)))
reject(lambda: parse(smap(0x1000, 0).replace(' 1 0 1 0\n', ' 1 0 2 0\n')))
reject(lambda: parse(smap(0x1000, 0).replace('DriverPfnmapRuns:', 'Other:')))
reject(lambda: parse(smap(0x1000, 0).replace(' 1 0 1 0\n', ' 1 0 1 2\n')))
reject(lambda: a.reconcile({1: parse(smap(0x1000, 0, pages=1) + smap(0x2000, 1, pages=1))}, {}))
assert len(a.m.parse_smaps(smap(0x1000, 0))[0]) == 8
print('native backing alias unions: PASS')
