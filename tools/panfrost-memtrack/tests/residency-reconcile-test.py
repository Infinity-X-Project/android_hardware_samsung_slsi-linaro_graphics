#!/usr/bin/env python3
import importlib.util
from pathlib import Path
import tempfile

spec = importlib.util.spec_from_file_location('residency', Path(__file__).resolve().parents[1] / 'residency-reconcile.py')
r = importlib.util.module_from_spec(spec)
spec.loader.exec_module(r)


def drm(cid=1, oid=8, flags=0, handles=1, pinned=4096, pages=2):
    return (f'drm-driver: panfrost\ndrm-client-id: {cid}\npanfrost-bo-version: 2\n'
            f'panfrost-bo: {oid} 16384 {pinned} {handles} {flags} 0\n'
            f'panfrost-bo-backing: {oid} {pages} 4096\npanfrost-bo-end: 1 1\n')


def reject(fn):
    try:
        fn()
    except ValueError:
        return
    raise AssertionError('accepted invalid observation')


x = r.parse(drm())
y = r.reconcile({(1, 4): x, (2, 5): x})
assert y['eligible_observed_native_bytes'] == 8192
assert y['observed_native_shares']['1']['numerator'] == 4096
assert y['authoritative_pss'] is False
assert r.reconcile({(1, 4): r.parse(drm(flags=2))})['eligible_observed_native_bytes'] == 0
assert r.reconcile({(1, 4): r.parse(drm(handles=2))})['eligible_observed_native_bytes'] == 0
assert r.reconcile({(1, 4): r.parse(drm(pages=5))})['eligible_observed_native_bytes'] == 0
assert r.reconcile({(1, 4): r.parse(drm(pages=0))})['eligible_observed_native_bytes'] == 0
reject(lambda: r.parse(drm().replace('8 2 4096', '8 2 1')))
reject(lambda: r.parse(drm().replace('panfrost-bo-backing:', 'missing:')))
reject(lambda: r.parse(drm().replace('8 2 4096', '8 18446744073709551615 4096')))
reject(lambda: r.reconcile({(1, 4): x, (2, 5): r.parse(drm(cid=2, pages=3))}))
exp = r.parse('exp_name: panfrost\nino: 100\nsize: 16384\npanfrost-export-bo: 8 16384\n')
assert r.reconcile({(1, 4): r.parse(drm(flags=1)), (2, 5): exp})['exports']['100']['bo_id'] == 8
reject(lambda: r.reconcile({(1, 4): x, (2, 5): exp}))
reject(lambda: r.parse('exp_name: panfrost\nino: 100\nsize: 16384\n'))
reject(lambda: r.parse('exp_name: other\nino: 100\nsize: 16384\npanfrost-export-bo: 8 16384\n'))
with tempfile.TemporaryDirectory() as td:
    root = Path(td)
    for name in ('a', 'b'):
        p = root / name
        (p / '1' / 'fdinfo').mkdir(parents=True)
        (p / 'boot_id').write_text('12345678-1234-1234-1234-123456789abc\n')
        (p / '1' / 'stat').write_text('1 (weird ) name) S ' + '0 ' * 18 + '100\n')
        (p / '1' / 'fdinfo' / '4').write_text(drm())
    assert r.compare(root / 'a', root / 'b')['matching_observations']
    reject(lambda: r.compare(root / 'a', root / 'a'))
    (root / 'b' / '1' / 'stat').write_text('1 (weird ) name) S ' + '0 ' * 18 + '101\n')
    reject(lambda: r.compare(root / 'a', root / 'b'))
print('residency reconciliation: PASS')
