#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Prepare a private Android ToF test directory using verified earlier artifacts."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent

def digest(p):
    with p.open('rb') as f:
        return hashlib.file_digest(f, 'sha256').hexdigest()

def checked(p, expected):
    if p.is_symlink() or not p.is_file() or digest(p) != expected:
        raise ValueError('Invalid artifact: ' + str(p))

def main():
    p = argparse.ArgumentParser(description=__doc__)
    for name in ('bundle', 'bridge', 'mesa', 'cc', 'blob', 'output'):
        p.add_argument('--' + name, required=True, type=Path)
    p.add_argument('--device', required=True, choices=('beyondx', 'd2s', 'd2x'))
    p.add_argument('--device-dir', required=True)
    a = p.parse_args()
    try:
        out = a.output.resolve()
        if out.exists() or any(out.is_relative_to(x.resolve()) for x in (a.bundle, a.bridge, a.mesa, HERE.parent.parent)):
            raise ValueError('Output must be fresh and outside input trees')
        if not re.fullmatch(r'/data/local/tmp/[A-Za-z0-9_-][A-Za-z0-9_.-]*', a.device_dir):
            raise ValueError('Use a single dedicated private test directory')
        m = json.loads((a.bundle / 'manifest.json').read_text())
        b = json.loads((a.bridge / 'manifest.json').read_text())
        if m['abi'] != 'arm64-v8a' or b['abi'] != m['abi'] or m['provider'] != 'libRusticlOpenCL.so.1' or m['loader'] not in ('libOpenCL.so', 'libOpenCL.so.1'):
            raise ValueError('Expected ARM64 Rusticl and OpenCL loader')
        if b['bundle_manifest_sha256'] != digest(a.bundle / 'manifest.json') or b['loader_path'] != a.device_dir + '/lib/' + m['loader']:
            raise ValueError('Bridge was built for a different bundle or device directory')
        if not {m['loader'], m['provider']} <= m['libraries'].keys():
            raise ValueError('Incomplete library manifest')
        for name, meta in m['libraries'].items():
            if not re.fullmatch(r'[A-Za-z0-9_+.-]+\.so(?:\.[0-9]+)*', name) or name == 'libGLES_mali.so':
                raise ValueError('Unsafe library name')
            checked(a.bundle / 'lib' / name, meta['sha256'])
        checked(a.bridge / 'libGLES_mali.so', b['sha256'])
        cc = a.cc.resolve(strict=True)
        # Preserve NDK compiler wrapper basename: resolving a symlink can lose its target triple.
        cc = a.cc.absolute()
        target = subprocess.check_output([str(cc), '-dumpmachine'], text=True).strip()
        if not target.startswith('aarch64') or 'android' not in target:
            raise ValueError('Expected ARM64 Android compiler')
        out.parent.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(prefix='tof-prepare-', dir=out.parent) as temp:
            d = Path(temp) / 'bundle'; d.mkdir()
            for sub in ('lib', 'bridge', 'empty-icd'): (d / sub).mkdir()
            for name in m['libraries']:
                shutil.copyfile(a.bundle / 'lib' / name, d / 'lib' / name)
                checked(d / 'lib' / name, m['libraries'][name]['sha256'])
            shutil.copyfile(a.bridge / 'libGLES_mali.so', d / 'bridge/libGLES_mali.so')
            checked(d / 'bridge/libGLES_mali.so', b['sha256'])
            subprocess.run([sys.executable, str(HERE.parent / 'panfrost-tof-cache/extract-sources.py'), a.device, str(a.blob), str(d / 'sources')], check=True)
            for source, name in ((HERE / 'compute-probe.c', 'compute-probe'), (HERE.parent / 'panfrost-tof-cache/cache-probe.c', 'cache-probe')):
                subprocess.run([str(cc), '-std=c11', '-Wall', '-Wextra', '-Werror', '-O2', '-I' + str(a.mesa.resolve() / 'include'), str(source), '-ldl', '-o', str(d / name)], check=True)
            shutil.copyfile(HERE / 'run-private.sh', d / 'run-private.sh')
            (d / 'target.txt').write_text(a.device + '\n' + a.device_dir + '\n')
            files = sorted(x for x in d.rglob('*') if x.is_file())
            (d / 'SHA256SUMS.txt').write_text(''.join(f'{digest(x)}  {x.relative_to(d)}\n' for x in files))
            d.rename(out)
        print('PREPARED only; no device deployment:', out)
        return 0
    except (OSError, ValueError, KeyError, TypeError, subprocess.CalledProcessError) as exc:
        print('FAILED:', exc, file=sys.stderr)
        return 1

if __name__ == '__main__':
    sys.exit(main())
