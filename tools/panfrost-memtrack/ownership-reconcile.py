#!/usr/bin/env python3
"""Conditional ownership ledger for two independent Batch 20C captures.

Never an Android HAL provider. Shares describe the observed holder set only;
no unobserved ownership, global snapshot or smaps PSS is inferred.
"""
import argparse
from collections import defaultdict
import importlib.util
import json
from pathlib import Path

spec = importlib.util.spec_from_file_location('alias', Path(__file__).with_name('alias-reconcile.py'))
a = importlib.util.module_from_spec(spec)
spec.loader.exec_module(a)
MAX_LINKS = 262144


def reconcile(maps, records):
    base = a.reconcile(maps, records)
    native = base['native_objects']
    vm = base['native_vma_observations']
    unions = base['native_backing_unions']
    clients = {}
    owners = defaultdict(set)
    desc = defaultdict(set)
    for (pid, _, _), item in records.items():
        if item is None:
            continue
        row, _, _ = item
        if row[0] == 'drm':
            _, cid, _, inventory = row
            clients[cid] = inventory  # Existing reconciliation checked equality.
            owners[cid].add(pid)
        elif row[0] == 'dmabuf':
            desc[row[1]].add(pid)
    objects = defaultdict(dict)
    for cid, inventory in clients.items():
        for oid, row in inventory.items():
            if objects[oid] and next(iter(objects[oid].values()))[:-1] != row[:-1]:
                raise ValueError('BO identity disagrees across clients')
            objects[oid][cid] = row
    exports = defaultdict(set)
    dma = {}
    for inode, entry in base['exports'].items():
        oid = entry['bo_id']
        exports[oid].add(int(inode))
        dma[int(inode)] = {'size': entry['size'], 'native_bo': oid,
                           'holders': set(entry['pids']), 'imported_bos': []}
        if str(oid) in vm and vm[str(oid)]['logical_bytes'] != entry['size']:
            raise ValueError('export and VMA sizes disagree')
    for inode, entry in base['imports']['imported_backings'].items():
        key = int(inode)
        row = dma.setdefault(key, {'size': entry['size'], 'native_bo': None,
                                   'holders': set(), 'imported_bos': []})
        if row['size'] != entry['size']:
            raise ValueError('native export and import size disagree')
        row['holders'].update(entry['drm_holder_pids'])
        row['imported_bos'] = entry['bo_ids']
    ledger = {}
    links = 0
    for key in sorted(set(native) | set(vm) | {str(oid) for oid in exports}, key=int):
        oid = int(key)
        n, v, u = native.get(key), vm.get(key), unions.get(key)
        holder = set(n['observed_holder_pids'] if n else ())
        holder.update(v['vma_holder_pids'] if v else ())
        for inode in exports[oid]:
            holder.update(dma[inode]['holders'])
        links += len(holder)
        if links > MAX_LINKS:
            raise ValueError('ownership link budget exceeded')
        sizes = {dma[inode]['size'] for inode in exports[oid]}
        if len(sizes) > 1:
            raise ValueError('native export sizes disagree')
        size = n['logical_bytes'] if n else v['logical_bytes'] if v else next(iter(sizes), None)
        resident = n['sampled_native_cache_bytes'] if n else v['sampled_native_cache_bytes'] if v else None
        reasons = []
        if not n:
            reasons.append('missing_native_handle_inventory')
        else:
            rows = list(objects[oid].values())
            size0, pinned, count, flags, vmas, _ = rows[0]
            if size0 != size or pinned > resident or resident > size:
                reasons.append('invalid_residency_bounds')
            if count != sum(row[-1] for row in rows):
                reasons.append('unobserved_handles')
            if flags & 1 or exports[oid]:
                reasons.append('exported_or_external_backing')
            if flags & 2 and (not v or not v['observed_vma_count_matches_driver']):
                reasons.append('unreconciled_cpu_mapping_history')
            if flags & 2 and u and u['normal_present_backing_bytes']:
                # A global normal-page union is NOT per-process smaps PSS.
                reasons.append('normal_page_pss_overlap_unresolved')
        if exports[oid] and 'exported_or_external_backing' not in reasons:
            reasons.append('exported_or_external_backing')
        if not holder:
            reasons.append('no_observed_holder')
        eligible = not reasons
        ledger[key] = {'logical_bytes': size, 'sampled_native_cache_bytes': resident,
                       'observed_holder_pids': sorted(holder), 'export_inodes': sorted(exports[oid]),
                       'exclusions': reasons,
                       'conditional_share_per_observed_holder':
                           {'numerator': resident, 'denominator': len(holder)} if eligible else None}
    dma_rows = {}
    for inode, row in sorted(dma.items()):
        holder = row['holders'] | desc[inode]
        if row['native_bo'] is not None:
            holder.update(ledger[str(row['native_bo'])]['observed_holder_pids'])
        links += len(holder)
        if links > MAX_LINKS:
            raise ValueError('ownership link budget exceeded')
        dma_rows[str(inode)] = {'logical_bytes': row['size'], 'native_bo': row['native_bo'],
                                'imported_bos': row['imported_bos'], 'observed_holder_pids': sorted(holder),
                                'exclusion': 'graphics_provider_and_resident_overlap_unresolved'}
    return {'schema': 1, 'native': ledger, 'dmabuf': dma_rows,
            'eligible_sampled_native_bytes': sum(x['sampled_native_cache_bytes'] for x in ledger.values()
                                                 if x['conditional_share_per_observed_holder'] is not None),
            'authoritative_pss': False, 'production_hal_supported': False,
            'atomic_snapshot_proven': False, 'complete_process_coverage_proven': False,
            'scope': 'conditional observed-holder shares; exported/imported and normal-PSS-overlap objects excluded'}


def compare(first, second):
    if first.resolve() == second.resolve():
        raise ValueError('two independent captures required')
    x, y = a.m.scan(first, with_runs=True), a.m.scan(second, with_runs=True)
    if x != y:
        raise ValueError('ownership observations changed')
    result = reconcile(x[3], x[4])
    result['matching_observations'] = True
    return result


if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('first', type=Path)
    p.add_argument('second', type=Path)
    args = p.parse_args()
    try:
        print(json.dumps(compare(args.first, args.second), indent=2, sort_keys=True))
    except (OSError, ValueError) as exc:
        p.exit(1, str(exc) + '\n')
