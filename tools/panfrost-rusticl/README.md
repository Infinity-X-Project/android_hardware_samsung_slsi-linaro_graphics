# Isolated Android Rusticl build and staging

These standalone build/staging tools do not install into the vendor partition
or change driver selection. The existing production Rusticl runtime is packaged
by the common vendor tree for the ToF bridge. Mesa/libdrm remain unmodified.
The uploaded Mesa 27 development snapshot's Android.mk does not package Rusticl;
its cross file uses /dev/null for llvm-config and can generate a dummy LLVM
subproject. That is insufficient for runtime OpenCL source compilation. Do not
turn on Rusticl using only BOARD_MESA3D_MESON_ARGS.

## Prerequisites (not included)

Use a compatible Mesa revision, Meson/Ninja, Python 3, Android NDK C/C++ and Rust
cross toolchains for the ABI, Rust >= 1.85 and bindgen >= 0.71.1 (as required by
the supplied Mesa), host tools, target libdrm, real LLVM and Clang libraries,
matching LLVMSPIRVLib and SPIRV-Tools >= 2024.1, mesa-libclc or libclc SPIR-V
bitcode, and other Mesa dependencies reported by Meson. Both host and target
compilers/dependencies must be available; target libraries must use Bionic.
Supply Meson cross and native files from your dependency/toolchain setup.
The cross file must use system=android, cpu_family=aarch64 or arm, little endian,
Android compiler targeting the intended API, Android Rust target and linker,
and isolated target pkg-config/CMake/LLVM discovery. The native file describes
host build tools and dependencies. Do not point cross dependency discovery at
host Linux libraries. Pin all source and toolchain versions. No network fetches
are performed by this tool; Meson automatic wraps are disabled.

## Build

From this directory (example paths, replace with real paths):

```sh
./rusticl-android.py build --abi arm64-v8a --api 35 \
  --mesa /path/to/mesa --cross /path/to/android-arm64.ini \
  --native /path/to/host.ini --output /path/to/new-build-arm64
```

Use the actual target SDK and toolchain API for your build. Repeat with
`--abi armeabi-v7a` and its independent cross file and output directory if
needed. The tool selects only Panfrost and Rusticl, with static libclc bitcode,
not EGL or Vulkan. Meson may expose further dependencies or Android-specific
build errors; success is not assumed. The output must be outside Mesa.

## Stage the ICD provider and a separately built Android OpenCL ICD loader

The Mesa target version script exports only three entry points. A normal OpenCL
ICD loader (e.g. Khronos) is required to expose the ToF functions; direct dlopen
of Rusticl with the [OpenCL provider probe](../panfrost-tof/) is not sufficient. Build the loader separately
for the same Android ABI using its supported build instructions. No upstream
source changes are authorized here. Example:

```sh
./rusticl-android.py stage --abi arm64-v8a \
  --provider /path/to/new-build-arm64/install/usr/lib/libRusticlOpenCL.so.1.0.0 \
  --loader /path/to/android/libOpenCL.so \
  --dep-dir /path/to/android/runtime-libraries \
  --output /path/to/new-icd-test-bundle
```

Repeat --dep-dir for each separate target dependency directory. Staging checks
ELF class, machine, endianness, SONAME, dynamic dependencies and exported symbols;
rejects ambiguous/missing libraries, RPATH/RUNPATH/TEXTREL and obvious GNU/Linux
runtime dependencies. It copies dependency closure by SONAME and writes hashes
and a local ICD manifest template. ELF checks cannot prove Bionic compatibility,
loader discovery, Android namespace access, API level or compute functionality.
The ICD file is not installed globally. Keep the bundle outside tracked trees.

## Runtime gate

For private test bundles, configure the loader's supported ICD discovery
mechanism and validate linker namespaces and SELinux before testing.
Do not overwrite libGLES_mali.so, libOpenCL.so symlinks or camera blobs. Production packaging and the SONAME adapter are provided by the common
vendor tree; the private tool does not replace them. Real ToF depth accuracy
and binary-cache/source fallback still require device validation. No fake OpenCL function successes or security bypasses are permitted.
