#!/usr/bin/env python3
import importlib.util
from pathlib import Path
import tempfile

spec = importlib.util.spec_from_file_location('mapping', Path(__file__).resolve().parents[1] / 'mapping-reconcile.py')
m = importlib.util.module_from_spec(spec)
spec.loader.exec_module(m)


def reject(fn):
    try:
        fn()
    except ValueError:
        return
    raise AssertionError('accepted invalid observation')


def smap(start=0x1000, oid=8, present=4096, normal=0, complete=1):
    return (f'{start:x}-{start + 4096:x} rw-s 00000000 00:00 0 /dev/dri/renderD128\n'
            f'Rss: {normal // 1024} kB\nDriverPfnmap: 1 {oid} 16384 2 4096 {present} {normal} {complete}\nVmFlags: rd wr sh pf\n')


def drm(cid=1, flags=2, vmas=1):
    return (f'drm-driver: panfrost\ndrm-client-id: {cid}\npanfrost-bo-version: 2\n'
            f'panfrost-bo: 8 16384 4096 1 {flags} {vmas}\n'
            'panfrost-bo-backing: 8 2 4096\npanfrost-bo-end: 1 1\n')


rows = m.parse_smaps(smap())
assert rows[0][-2:] == (4096, 0)
assert m.parse_smaps(smap(normal=4096))[0][-1] == 4096
reject(lambda: m.parse_smaps(smap(complete=0)))
reject(lambda: m.parse_smaps(smap(present=8192)))
reject(lambda: m.parse_smaps(smap(normal=8192)))
reject(lambda: m.parse_smaps(smap().replace(' pf', '')))
reject(lambda: m.parse_smaps(smap() + smap()))
reject(lambda: m.parse_smaps(smap()[:-1]))
reject(lambda: m.parse_smaps(smap().replace(' 2 4096 ', ' 5 4096 ')))
rec = {(1, 1, 4): m.r.parse(drm()), (1, 2, 4): m.r.parse(drm())}
y = m.reconcile({3: rows}, rec)
assert y['native_vma_observations']['8']['observed_holder_pids'] == [1, 3]
assert y['native_vma_observations']['8']['vma_only_observed_pids'] == [3]
assert y['native_vma_observations']['8']['observed_vma_count_matches_driver']
assert y['authoritative_pss'] is False
assert m.reconcile({3: rows}, {})['native_vma_observations']['8']['vma_only_observed_pids'] == [3]
reject(lambda: m.reconcile({3: rows}, {(1, 1, 4): m.r.parse(drm(flags=0, vmas=0))}))
assert len(m.parse_smaps(smap() + smap(0x2000))) == 2
with tempfile.TemporaryDirectory() as td:
    root = Path(td)
    for name in ('a', 'b'):
        cap = root / name
        p = cap / 'processes' / '1'
        (p / 'task' / '1' / 'fdinfo').mkdir(parents=True)
        (p / 'task' / '2' / 'fdinfo').mkdir(parents=True)
        (cap / 'boot_id').write_text('12345678-1234-1234-1234-123456789abc\n')
        (p / 'stat').write_text('1 (leader) S ' + '0 ' * 18 + '100\n')
        (p / 'smaps').write_text(smap())
        for tid in (1, 2):
            t = p / 'task' / str(tid)
            (t / 'stat').write_text(f'{tid} (thread) S ' + '0 ' * 18 + '100\n')
            (t / 'status').write_text(f'Tgid:\t1\nPid:\t{tid}\n')
        (p / 'task' / '2' / 'fdinfo' / '4').write_text(drm())
    assert m.compare(root / 'a', root / 'b')['matching_observations']
    (root / 'b/processes/1/task/2/status').write_text('Tgid:\t2\nPid:\t2\n')
    reject(lambda: m.compare(root / 'a', root / 'b'))
print('native mapping and thread reconciliation: PASS')
