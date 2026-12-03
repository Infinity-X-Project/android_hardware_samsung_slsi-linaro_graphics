#!/usr/bin/env python3
import importlib.util
from pathlib import Path
from fractions import Fraction
spec = importlib.util.spec_from_file_location('ownership', Path(__file__).resolve().parents[1] / 'ownership-reconcile.py')
o = importlib.util.module_from_spec(spec)
spec.loader.exec_module(o)
parse = o.a.m.r.parse


def drm(cid=1, oid=8, flags=0, handles=1, pages=2, vmas=0):
    text = (f'drm-driver: panfrost\ndrm-client-id: {cid}\npanfrost-bo-version: 2\n'
            f'panfrost-bo: {oid} 16384 4096 {handles} {flags} {vmas}\n')
    text += (f'panfrost-bo-import: {oid} 100 16384\n' if flags & 4 else
             f'panfrost-bo-backing: {oid} {pages} 4096\n')
    return parse(text + 'panfrost-bo-end: 1 1\n')


def mapping(kind=0):
    return ((4096, 8192, 8, 16384, 2, 4096, 4096, 4096 * kind, ((0, 1, kind),)),)


def reject(fn):
    try:
        fn()
    except ValueError:
        return
    raise AssertionError('accepted invalid inventory')


x = drm()
y = o.reconcile({}, {(1, 1, 4): x, (1, 2, 4): x, (2, 2, 4): x, (3, 3, 4): x})
n = y['native']['8']; share = n['conditional_share_per_observed_holder']
assert n['observed_holder_pids'] == [1, 2, 3]
assert Fraction(**share) * 3 == 8192
assert y['eligible_sampled_native_bytes'] == 8192 and not y['authoritative_pss']
assert not y['production_hal_supported']
assert o.reconcile({}, {(1, 1, 4): drm(handles=2)})['native']['8']['exclusions'] == ['unobserved_handles']
x = drm(flags=2, vmas=1)
y = o.reconcile({2: mapping()}, {(1, 1, 4): x})
assert y['native']['8']['observed_holder_pids'] == [1, 2]
assert y['native']['8']['conditional_share_per_observed_holder'] == {'numerator': 8192, 'denominator': 2}
assert 'normal_page_pss_overlap_unresolved' in o.reconcile({2: mapping(1)}, {(1, 1, 4): x})['native']['8']['exclusions']
assert 'unreconciled_cpu_mapping_history' in o.reconcile({}, {(1, 1, 4): x})['native']['8']['exclusions']
assert 'missing_native_handle_inventory' in o.reconcile({2: mapping()}, {})['native']['8']['exclusions']
e = parse('exp_name: panfrost\nino: 100\nsize: 16384\npanfrost-export-bo: 8 16384\n')
y = o.reconcile({}, {(1, 1, 4): drm(flags=1), (2, 2, 4): e, (3, 3, 4): drm(cid=2, oid=9, flags=4)})
assert y['native']['8']['observed_holder_pids'] == [1, 2, 3]
assert y['native']['8']['conditional_share_per_observed_holder'] is None
assert y['dmabuf']['100']['imported_bos'] == [9] and y['dmabuf']['100']['native_bo'] == 8
assert y['dmabuf']['100']['observed_holder_pids'] == [1, 2, 3]
assert y['eligible_sampled_native_bytes'] == 0
assert o.reconcile({}, {(2, 2, 4): e})['native']['8']['sampled_native_cache_bytes'] is None
reject(lambda: o.reconcile({}, {(1, 1, 4): drm(), (2, 2, 4): e}))
print('conditional ownership policy: PASS')
