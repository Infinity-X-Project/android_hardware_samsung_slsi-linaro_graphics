#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Extract known source blocks from an exact, user-supplied ToF ELF."""
import argparse
import hashlib
import json
from pathlib import Path
import re


def digest(data):
    return hashlib.sha256(data).hexdigest()


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('device', choices=('beyondx', 'd2s', 'd2x'))
    p.add_argument('blob', type=Path)
    p.add_argument('output', type=Path)
    args = p.parse_args()
    catalog = json.loads(Path(__file__).with_name('sources.json').read_text())
    entry = catalog[args.device]
    if args.blob.stat().st_size > 32 * 1024 * 1024:
        p.error('unexpected blob size')
    data = args.blob.read_bytes()
    if digest(data) != entry['blob_sha256']:
        p.error('unknown blob revision; do not guess source offsets')
    sources = []
    for n, item in enumerate(entry['sources']):
        start = item['offset']
        end = start + item['length']
        source = data[start:end]
        names = [x.decode() for x in re.findall(rb'__kernel\s+void\s+(\w+)', source)]
        if (len(source) != item['length'] or digest(source) != item['sha256']
                or names != item['kernels'] or b'\0' in source):
            p.error('source integrity check failed')
        sources.append((f'{n:02d}.cl', source, names))
    args.output.mkdir(parents=True, exist_ok=False)
    with (args.output / 'kernels.tsv').open('x') as manifest:
        for name, source, names in sources:
            (args.output / name).write_bytes(source)
            manifest.write('\t'.join([name, *names]) + '\n')
    print(f'Extracted {len(sources)} source blocks from verified {args.device} blob')


if __name__ == '__main__':
    main()
