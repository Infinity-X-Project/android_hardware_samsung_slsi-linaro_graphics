#!/usr/bin/env python3
"""Join imported GEM objects to observed DMA-BUF descriptors by boot-local inode.

Offline qualification only. Neither fdinfo nor a matching inode proves a
complete holder set, a stable process snapshot, or CPU PSS. Never use the
result to publish production Memtrack records.
"""
import argparse
import importlib.util
import json
import re
from pathlib import Path

spec = importlib.util.spec_from_file_location('bo_accounting', Path(__file__).with_name('bo-accounting.py'))
bo = importlib.util.module_from_spec(spec)
spec.loader.exec_module(bo)


def parse_fd(text):
    result = bo.parse(text)
    if result is not None:
        cid, objects = result
        imports = {}
        for line in text.splitlines():
            if not line.startswith('panfrost-bo-import:'):
                continue
            oid, inode, size = bo.numbers(line.partition(':')[2], 3)
            if not inode or not size or oid not in objects or not objects[oid][3] & 4:
                raise ValueError('invalid imported BO identity')
            # Duplicate handles in one DRM client repeat the same import row.
            if oid in imports and imports[oid] != (inode, size):
                raise ValueError('import identity changed')
            imports[oid] = (inode, size)
        for oid, row in objects.items():
            if row[3] & 4 and oid not in imports:
                raise ValueError('import identity missing; use updated kernel')
        return ('drm', cid, imports, objects)
    def values(key):
        return [l.partition(':')[2].strip() for l in text.splitlines() if l.startswith(key + ':')]
    names = values('exp_name')
    if not names:
        return None
    ino, sizes = values('ino'), values('size')
    if len(names) != 1 or not names[0] or len(ino) != 1 or len(sizes) != 1:
        raise ValueError('invalid DMA-BUF fdinfo')
    inode, = bo.numbers(ino[0], 1)
    size, = bo.numbers(sizes[0], 1)
    if not inode or not size:
        raise ValueError('zero DMA-BUF inode or size')
    return ('dmabuf', inode, size, names[0])


def reconcile(records):
    clients, objects, buffers = {}, {}, {}
    for pid, row in records:
        if row[0] == 'drm':
            _, cid, imports, inventory = row
            if cid in clients and clients[cid] != (imports, inventory):
                raise ValueError('DRM client changed across captures')
            clients[cid] = (imports, inventory)
            for oid, (inode, size) in imports.items():
                obj = objects.setdefault(oid, {'inode': inode, 'size': size, 'pids': set(), 'clients': set()})
                if (obj['inode'], obj['size']) != (inode, size):
                    raise ValueError('imported BO changed across clients')
                obj['pids'].add(pid); obj['clients'].add(cid)
        else:
            _, inode, size, exporter = row
            buf = buffers.setdefault(inode, {'size': size, 'exporter': exporter, 'pids': set()})
            if (buf['size'], buf['exporter']) != (size, exporter):
                raise ValueError('DMA-BUF identity changed')
            buf['pids'].add(pid)
    links = {}
    for oid, obj in objects.items():
        inode = obj['inode']; size = obj['size']
        link = links.setdefault(inode, {'size': size, 'bo_ids': set(), 'drm_holder_pids': set()})
        if link['size'] != size:
            raise ValueError('inconsistent size for imported DMA-BUF')
        link['bo_ids'].add(oid); link['drm_holder_pids'].update(obj['pids'])
    for inode, link in links.items():
        buf = buffers.get(inode)
        if buf and buf['size'] != link['size']:
            raise ValueError('GEM/DMA-BUF size mismatch')
        link['bo_ids'] = sorted(link['bo_ids'])
        link['drm_holder_pids'] = sorted(link['drm_holder_pids'])
        link['observed_fd_pids'] = sorted(buf['pids']) if buf else []
        link['exporter'] = buf['exporter'] if buf else None
        link['descriptor_observed'] = buf is not None
    return {'imported_backings': {str(k): v for k,v in sorted(links.items())},
            'unique_imported_backing_bytes': sum(v['size'] for v in links.values()),
            'complete_process_coverage_proven': False,
            'scope': 'observed backing sizes, not resident memory or PSS; single boot/capture required'}


def scan(root):
    records = []; count = total = 0
    for pid in sorted(root.iterdir()):
        if not re.fullmatch(r'[1-9][0-9]{0,9}', pid.name): continue
        for fd in sorted((pid / 'fdinfo').iterdir()):
            if not re.fullmatch(r'[0-9]+', fd.name): continue
            count += 1
            if count > bo.MAX_FILES: raise ValueError('capture file limit exceeded')
            with fd.open('rb') as f: raw = f.read(bo.MAX_BYTES + 1)
            total += len(raw)
            if len(raw) > bo.MAX_BYTES or total > 128 * 1024 * 1024 or not raw.endswith(b'\n'):
                raise ValueError('oversized or truncated capture')
            row = parse_fd(raw.decode('ascii', errors='strict'))
            if row is not None: records.append((int(pid.name), row))
    if not records: raise ValueError('no observations')
    return reconcile(records)


if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('capture', type=Path)
    a = p.parse_args()
    try: print(json.dumps(scan(a.capture), indent=2, sort_keys=True))
    except (OSError, ValueError) as e: p.exit(1, str(e) + '\n')
