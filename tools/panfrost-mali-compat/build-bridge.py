#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Build an isolated OpenCL-only Mali SONAME bridge from a Batch 2 bundle."""
import argparse
import hashlib
import importlib.util
import json
from pathlib import Path
import re
import subprocess
import sys
import tempfile

sys.dont_write_bytecode = True
HERE = Path(__file__).resolve().parent
spec = importlib.util.spec_from_file_location('rusticl_stage', HERE.parent / 'panfrost-rusticl/rusticl-android.py')
stage = importlib.util.module_from_spec(spec)
spec.loader.exec_module(stage)


def digest(path):
    h = hashlib.sha256()
    with path.open('rb') as f:
        for block in iter(lambda: f.read(1024 * 1024), b''):
            h.update(block)
    return h.hexdigest()


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--bundle', required=True, type=Path)
    p.add_argument('--mesa', required=True, type=Path)
    p.add_argument('--cc', required=True, type=Path, help='NDK target clang executable')
    p.add_argument('--device-dir', required=True, help='Absolute dedicated Android test bundle directory under /data/local/tmp')
    p.add_argument('--output', required=True, type=Path, help='New directory outside input trees')
    p.add_argument('--readelf', default='readelf')
    a = p.parse_args()
    try:
        bundle, mesa, out = a.bundle.resolve(strict=True), a.mesa.resolve(strict=True), a.output.resolve()
        if out.exists() or out.is_relative_to(bundle) or out.is_relative_to(mesa) or out.is_relative_to(HERE.parent.parent):
            raise ValueError('Output must be a new directory outside all source and bundle trees')
        if not re.fullmatch(r'/data/local/tmp/[A-Za-z0-9_-][A-Za-z0-9_.-]*(/[A-Za-z0-9_-][A-Za-z0-9_.-]*)*', a.device_dir):
            raise ValueError('Use a dedicated /data/local/tmp test directory')
        m = json.loads((bundle / 'manifest.json').read_text())
        abi, loader = m['abi'], m['loader']
        if abi not in ('arm64-v8a', 'armeabi-v7a') or loader not in ('libOpenCL.so', 'libOpenCL.so.1'):
            raise ValueError('Unsupported ABI or loader SONAME')
        required = set(re.findall(r'^TOF_SYMBOL\((\w+)\)', (HERE.parent / 'panfrost-tof/required-symbols.h').read_text(), re.M))
        if len(required) != 39 or m['provider'] != 'libRusticlOpenCL.so.1':
            raise ValueError('Unexpected required symbol set or provider')
        libs = m['libraries']
        if loader not in libs or m['provider'] not in libs:
            raise ValueError('Incomplete bundle')
        for name, meta in libs.items():
            if not stage.NAME.fullmatch(name) or name in ('.', '..', 'libGLES_mali.so'):
                raise ValueError('Unsafe library name: ' + name)
            lib = bundle / 'lib' / name
            if lib.is_symlink() or not lib.is_file() or digest(lib) != meta['sha256']:
                raise ValueError('Bundle hash mismatch: ' + name)
            info = stage.elf(lib, abi, a.readelf)
            if info['soname'] != name or info['needed'] != meta['needed']:
                raise ValueError('Bundle ELF metadata mismatch: ' + name)
            if name == loader and not required <= info['exports']:
                raise ValueError('Incomplete OpenCL loader')
            if name == m['provider'] and not stage.ICD <= info['exports']:
                raise ValueError('Incomplete Rusticl provider')
        cc = a.cc.absolute()
        target = subprocess.check_output([str(cc), '-dumpmachine'], text=True).strip()
        if 'android' not in target or not target.startswith('aarch64' if abi == 'arm64-v8a' else ('arm', 'thumb')):
            raise ValueError('Compiler does not target requested Android ABI: ' + target)
        if not (mesa / 'include/CL/cl.h').is_file():
            raise ValueError('Missing Mesa OpenCL headers')
        out.parent.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(prefix='tof-bridge-', dir=out.parent) as tmp:
            lib = Path(tmp) / 'libGLES_mali.so'
            loader_path = a.device_dir + '/lib/' + loader
            subprocess.run([str(cc), '-std=c11', '-Wall', '-Wextra', '-Werror', '-O2', '-fPIC', '-shared',
                            '-I' + str(mesa / 'include'), '-DTOF_LOADER_PATH="' + loader_path + '"',
                            str(HERE / 'mali-opencl.c'), '-Wl,-soname,libGLES_mali.so', '-Wl,--no-undefined',
                            '-Wl,--version-script=' + str(HERE / 'exports.map'), '-ldl', '-pthread', '-o', str(lib)], check=True)
            info = stage.elf(lib, abi, a.readelf)
            if info['soname'] != 'libGLES_mali.so' or info['exports'] != required:
                raise ValueError('Unexpected bridge exports: ' + str(sorted(info['exports'] ^ required)))
            out.mkdir()
            (out / lib.name).write_bytes(lib.read_bytes())
            (out / 'manifest.json').write_text(json.dumps({'abi': abi, 'loader_path': loader_path,
                'bundle_manifest_sha256': digest(bundle / 'manifest.json'), 'sha256': digest(out / lib.name),
                'exports': sorted(required), 'runtime_verified': False}, indent=2) + '\n')
        print('BUILT (isolated; not installed or runtime verified):', out)
        return 0
    except (OSError, ValueError, KeyError, TypeError, subprocess.CalledProcessError) as exc:
        print('FAILED:', exc, file=sys.stderr)
        return 1


if __name__ == '__main__':
    sys.exit(main())
