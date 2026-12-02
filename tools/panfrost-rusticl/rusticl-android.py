#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Isolated Mesa Rusticl Android cross-build and ICD test bundle staging."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys

ABI = {"arm64-v8a": ("aarch64", "ELF64", "AArch64"),
       "armeabi-v7a": ("arm", "ELF32", "ARM")}
# Platform libraries are not copied; visibility must still be verified on device.
SYSTEM = {"libc.so", "libm.so", "libdl.so", "liblog.so", "libandroid.so"}
ICD = {"clIcdGetPlatformIDsKHR", "clGetPlatformInfo", "clGetExtensionFunctionAddress"}
NAME = re.compile(r"[A-Za-z0-9_+.-]+\.so(?:\.[0-9]+)*\Z")


def fail(message):
    raise ValueError(message)


def run(*args, capture=False):
    return subprocess.run([str(a) for a in args], check=True, text=True,
                          stdout=subprocess.PIPE if capture else None).stdout


def existing(value):
    return Path(value).resolve(strict=True)


def fresh(value):
    path = Path(value).resolve()
    if path.exists():
        fail(f"Output already exists: {path}")
    return path


def below(path, root):
    return path == root or root in path.parents


def build(args):
    source, cross, native = map(existing, (args.mesa, args.cross, args.native))
    out = fresh(args.output)
    if below(out, source):
        fail("Build output must be outside Mesa source")
    for name in ("meson.build", "meson.options", "src/gallium/targets/rusticl/meson.build"):
        if not (source / name).is_file():
            fail(f"Missing Mesa source: {name}")
    if not 25 <= args.api <= 10000:
        fail("Invalid Android platform API")
    out.mkdir(parents=True)
    # Use a private environment; host pkg-config paths must not leak into target.
    for name in ("PKG_CONFIG_PATH", "PKG_CONFIG_LIBDIR", "PKG_CONFIG_SYSROOT_DIR"):
        os.environ.pop(name, None)
    # Cross file must explicitly describe target dependencies and tools.
    options = ["-Dplatforms=android", f"-Dplatform-sdk-version={args.api}",
               "-Dgallium-drivers=panfrost", "-Dvulkan-drivers=",
               "-Dgallium-rusticl=true", "-Dgallium-rusticl-enable-drivers=panfrost",
               "-Dllvm=enabled", "-Dspirv-tools=enabled", "-Dstatic-libclc=all",
               "-Dopengl=false", "-Dgles1=disabled", "-Dgles2=disabled",
               "-Degl=disabled", "-Dgbm=disabled", "-Dglx=disabled",
               "-Dgallium-va=disabled", "-Dandroid-libbacktrace=disabled",
               "-Dbuild-tests=false", "-Dvalgrind=disabled"]
    bdir = out / "build"
    run("meson", "setup", bdir, source, "--cross-file", cross, "--native-file", native,
        "--wrap-mode=nodownload", "--prefix=/usr", "--libdir=lib", "--buildtype=release", *options)
    machines = json.loads(run("meson", "introspect", "--machines", bdir, capture=True))
    host = machines["host"]
    if host["system"] != "android" or host["cpu_family"] != ABI[args.abi][0] or host["endian"] != "little":
        fail(f"Incorrect Meson target: {host}")
    run("meson", "compile", "-C", bdir)
    run("meson", "install", "-C", bdir, "--destdir", out / "install", "--no-rebuild")
    provider = out / "install/usr/lib/libRusticlOpenCL.so.1.0.0"
    info = elf(provider, args.abi, args.readelf)
    if info["soname"] != "libRusticlOpenCL.so.1" or not ICD <= info["exports"]:
        fail("Mesa output does not expose the expected Rusticl ICD ABI")
    print(f"BUILD COMPLETE (not device tested): {provider}")


def elf(path, abi, readelf):
    path = existing(path)
    if not path.is_file():
        fail(f"Not a library: {path}")
    header = run(readelf, "-hW", path, capture=True)
    fields = dict(re.findall(r"^\s*(Class|Data|Machine|Type):\s*(.*?)\s*$", header, re.M))
    _, cls, machine = ABI[abi]
    if (fields.get("Class") != cls or fields.get("Machine") != machine or
            "little endian" not in fields.get("Data", "") or
            not fields.get("Type", "").startswith("DYN")):
        fail(f"Wrong ELF architecture/type: {path}")
    dyn = run(readelf, "-dW", path, capture=True)
    if re.search(r"\((?:RPATH|RUNPATH|TEXTREL)\)", dyn):
        fail(f"Unexpected RPATH, RUNPATH or TEXTREL: {path}")
    sonames = re.findall(r"\(SONAME\).*?\[([^]]+)\]", dyn)
    if len(sonames) != 1 or not NAME.fullmatch(sonames[0]):
        fail(f"Missing or invalid SONAME: {path}")
    needed = re.findall(r"\(NEEDED\).*?\[([^]]+)\]", dyn)
    if any(not NAME.fullmatch(n) or n.endswith(".so.6") or n in {"libpthread.so.0", "libdl.so.2", "ld-linux-aarch64.so.1"} for n in needed):
        fail(f"Invalid or GNU/Linux runtime dependency: {path}: {needed}")
    exports = set()
    for line in run(readelf, "--dyn-syms", "-W", path, capture=True).splitlines():
        col = line.split()
        if len(col) >= 8 and col[0].endswith(":") and col[4] in {"GLOBAL", "WEAK"} and col[5] in {"DEFAULT", "PROTECTED"} and col[6] != "UND":
            exports.add(col[7].split("@")[0])
    return {"soname": sonames[0], "needed": needed, "exports": exports}


def stage(args):
    out = fresh(args.output)
    provider, loader = map(existing, (args.provider, args.loader))
    depdirs = [existing(d) for d in args.dep_dir]
    if any(not d.is_dir() for d in depdirs):
        fail("Dependency paths must be directories")
    if any(below(out, d) for d in depdirs) or below(out, provider.parent) or below(out, loader.parent):
        fail("Bundle output must be separate from library inputs")
    symbols = (Path(__file__).resolve().parent.parent / "panfrost-tof/required-symbols.h").read_text()
    required = set(re.findall(r"^TOF_SYMBOL\((\w+)\)", symbols, re.M))
    if len(required) != 39:
        fail("Batch 1 symbol manifest missing or unexpected")
    pinfo, linfo = [elf(p, args.abi, args.readelf) for p in (provider, loader)]
    if pinfo["soname"] != "libRusticlOpenCL.so.1" or not ICD <= pinfo["exports"]:
        fail("Not the expected Rusticl ICD provider")
    if linfo["soname"] not in {"libOpenCL.so", "libOpenCL.so.1"} or not required <= linfo["exports"]:
        fail(f"Loader ABI mismatch; missing symbols: {sorted(required - linfo['exports'])}")
    libs = {}
    def add(path, expected=None):
        info = elf(path, args.abi, args.readelf)
        name = info["soname"]
        if expected and name != expected:
            fail(f"SONAME mismatch: wanted {expected}, got {name}")
        if name in SYSTEM or name == "libGLES_mali.so":
            fail(f"Refusing to stage platform or proprietary GPU library: {name}")
        if name in libs:
            if libs[name][0] != path:
                fail(f"Ambiguous dependency: {name}")
            return
        libs[name] = (path, info)
        resolve(info)
    # Register both explicit roots before following any dependency edges.
    libs[pinfo["soname"]] = (provider, pinfo)
    libs[linfo["soname"]] = (loader, linfo)
    def resolve(info):
        for dep in info["needed"]:
            if dep in SYSTEM or dep in libs:
                continue
            matches = {existing(d / dep) for d in depdirs if (d / dep).is_file()}
            if len(matches) != 1:
                fail(f"Dependency {dep}: expected exactly one candidate, found {len(matches)}")
            add(matches.pop(), dep)
    resolve(pinfo)
    resolve(linfo)
    out.mkdir(parents=True)
    (out / "lib").mkdir()
    manifest = {}
    for name, (path, info) in sorted(libs.items()):
        target = out / "lib" / name
        shutil.copyfile(path, target)
        manifest[name] = {"sha256": hashlib.sha256(target.read_bytes()).hexdigest(),
                          "needed": info["needed"]}
    # This template is not installed into Android or global ICD discovery paths.
    (out / "rusticl.icd").write_text("libRusticlOpenCL.so.1\n")
    (out / "manifest.json").write_text(json.dumps({"abi": args.abi, "loader": linfo["soname"],
        "provider": pinfo["soname"], "libraries": manifest,
        "platform_libraries": sorted(SYSTEM), "runtime_verified": False}, indent=2) + "\n")
    print(f"STAGED (not installed or device tested): {out}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest="action", required=True)
    for action, fn in (("build", build), ("stage", stage)):
        p = sub.add_parser(action)
        p.add_argument("--abi", choices=ABI, required=True)
        p.add_argument("--output", required=True)
        p.add_argument("--readelf", default="readelf")
        p.set_defaults(fn=fn)
        if action == "build":
            for key in ("mesa", "cross", "native"):
                p.add_argument("--" + key, required=True)
            p.add_argument("--api", type=int, required=True)
        else:
            p.add_argument("--provider", required=True)
            p.add_argument("--loader", required=True)
            p.add_argument("--dep-dir", action="append", default=[])
    args = parser.parse_args()
    try:
        args.fn(args)
    except (OSError, ValueError, subprocess.CalledProcessError, KeyError) as exc:
        print(f"FAILED: {exc}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
