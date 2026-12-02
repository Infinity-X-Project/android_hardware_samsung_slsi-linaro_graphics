#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Opt-in Android llvmpipe/Rusticl build; never installs system libraries."""
import argparse
import importlib.util
import json
import os
from pathlib import Path
import sys
import subprocess
sys.dont_write_bytecode = True
HERE = Path(__file__).resolve().parent
spec = importlib.util.spec_from_file_location('stage', HERE.parent / 'panfrost-rusticl/rusticl-android.py')
stage = importlib.util.module_from_spec(spec)
spec.loader.exec_module(stage)


def main():
    p = argparse.ArgumentParser(description=__doc__)
    for name in ('mesa', 'cross', 'native', 'output'):
        p.add_argument('--' + name, required=True)
    p.add_argument('--api', type=int, required=True)
    p.add_argument('--readelf', default='readelf')
    a = p.parse_args()
    try:
        source, cross, native = map(stage.existing, (a.mesa, a.cross, a.native))
        out = stage.fresh(a.output)
        if stage.below(out, source) or stage.below(out, HERE.parent.parent):
            raise ValueError('Output must be outside sources')
        if not 25 <= a.api <= 10000:
            raise ValueError('Invalid Android API')
        for name in ('meson.build', 'meson.options', 'src/gallium/targets/rusticl/meson.build'):
            if not (source / name).is_file(): raise ValueError('Missing Mesa file: ' + name)
        out.mkdir(parents=True)
        for name in ('PKG_CONFIG_PATH', 'PKG_CONFIG_LIBDIR', 'PKG_CONFIG_SYSROOT_DIR'):
            os.environ.pop(name, None)
        bdir = out / 'build'
        stage.run('meson', 'setup', bdir, source, '--cross-file', cross, '--native-file', native,
                  '--wrap-mode=nodownload', '--prefix=/usr', '--libdir=lib', '--buildtype=release',
                  '-Dplatforms=android', f'-Dplatform-sdk-version={a.api}', '-Dgallium-drivers=llvmpipe',
                  '-Dvulkan-drivers=', '-Dgallium-rusticl=true', '-Dgallium-rusticl-enable-drivers=auto',
                  '-Dllvm=enabled', '-Dspirv-tools=enabled', '-Dstatic-libclc=all', '-Dopengl=false',
                  '-Dgles1=disabled', '-Dgles2=disabled', '-Degl=disabled', '-Dgbm=disabled',
                  '-Dglx=disabled', '-Dgallium-va=disabled', '-Dandroid-libbacktrace=disabled',
                  '-Dbuild-tests=false', '-Dvalgrind=disabled')
        host = json.loads(stage.run('meson', 'introspect', '--machines', bdir, capture=True))['host']
        if (host['system'], host['cpu_family'], host['endian']) != ('android', 'aarch64', 'little'):
            raise ValueError('Expected Android ARM64 cross target')
        stage.run('meson', 'compile', '-C', bdir)
        stage.run('meson', 'install', '-C', bdir, '--destdir', out / 'install', '--no-rebuild')
        provider = out / 'install/usr/lib/libRusticlOpenCL.so.1.0.0'
        info = stage.elf(provider, 'arm64-v8a', a.readelf)
        if info['soname'] != 'libRusticlOpenCL.so.1' or not stage.ICD <= info['exports']:
            raise ValueError('Unexpected Rusticl ABI')
        print('BUILT CPU candidate, not device tested:', provider)
        return 0
    except (OSError, ValueError, KeyError, subprocess.CalledProcessError) as exc:
        print('FAILED:', exc, file=sys.stderr)
        return 1

if __name__ == '__main__':
    sys.exit(main())
