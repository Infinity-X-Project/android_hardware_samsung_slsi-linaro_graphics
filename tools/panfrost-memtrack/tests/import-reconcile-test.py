#!/usr/bin/env python3
import importlib.util
from pathlib import Path
spec = importlib.util.spec_from_file_location('reconcile', Path(__file__).parents[1] / 'import-reconcile.py')
m = importlib.util.module_from_spec(spec); spec.loader.exec_module(m)
text = '''drm-driver: panfrost
drm-client-id: 7
panfrost-bo-version: 2
panfrost-bo: 3 8192 0 2 4 0
panfrost-bo-import: 3 17 8192
panfrost-bo: 3 8192 0 2 4 0
panfrost-bo-import: 3 17 8192
panfrost-bo-end: 2 1
'''
dma = 'ino:\t17\nsize:\t8192\nexp_name:\tsystem\n'
a, b = m.parse_fd(text), m.parse_fd(dma)
r = m.reconcile([(10,a),(11,a),(12,b),(12,b)])
assert r['unique_imported_backing_bytes'] == 8192
assert r['imported_backings']['17']['drm_holder_pids'] == [10,11]
assert r['imported_backings']['17']['observed_fd_pids'] == [12]
assert not r['complete_process_coverage_proven']
assert not m.reconcile([(10,a)])['imported_backings']['17']['descriptor_observed']
for invalid in (text.replace('3 17 8192','3 0 8192'), text.replace('panfrost-bo-import:','ignored:'), text.replace('3 17 8192','3 18 8192',1), dma.replace('8192','0')):
    try: m.parse_fd(invalid)
    except ValueError: pass
    else: raise AssertionError('invalid accepted')
try: m.reconcile([(10,a),(12,m.parse_fd(dma.replace('8192','4096')))])
except ValueError: pass
else: raise AssertionError('mismatch accepted')
