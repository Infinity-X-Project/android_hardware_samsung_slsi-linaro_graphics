# Isolated ToF OpenCL ABI bridge

Batch 3 implements a typed, OpenCL-only shared library with SONAME
`libGLES_mali.so`. This is **not** a replacement EGL/GLES/Vulkan driver and
must never overwrite the running system's Mali library. The three supplied
64-bit ToF datapath blobs import 39 distinct OpenCL functions in total; the
bridge exports exactly those functions and passes all arguments, callbacks,
return values and error codes through to the selected ICD loader. It does not
translate proprietary compute binaries or change driver selection.

## Build and test

Run the host-only tests (synthetic provider, no GPU):

```sh
bash test-host.sh /path/to/mesa
```

After building and staging the real Android Rusticl provider and compatible
ICD loader with Batch 2, build against the same Mesa headers and target ABI:

```sh
python3 build-bridge.py --bundle /path/to/staged-arm64 \
  --mesa /path/to/mesa --cc /path/to/ndk/bin/aarch64-linux-android35-clang \
  --device-dir /data/local/tmp/panfrost-tof-test \
  --output /path/to/new-bridge-arm64
```

The tool checks the staged manifest, ELF architectures, required symbols,
SONAMEs, and file digests. The bridge binds to an explicit absolute loader
path (`<device-dir>/lib/<loader-soname>`), not the global Mali OpenCL aliases.
The output contains the bridge and a separate manifest. Copy it only into a
private test location, separate from the loader and existing vendor libraries.
Do not install it in `/vendor/lib64`, `/vendor/lib`, or globally configure ICD
files. Actual device test commands depend on the selected ICD loader's
private provider discovery mechanism and Android linker namespace policy;
these are not verified here. Do not run the ToF proprietary stack with the
bridge until the real provider passes Batch 1 and its isolated loader setup
has been validated. Both actual ToF implementations in the supplied archives
are ELF64; ARM32 builds are optional, not a demonstrated requirement.

## Lifecycle and failure behavior

`pthread_once` resolves the entire required API on first use. Every entry
point must come from the explicitly named loader object; self-resolution and
transitive symbol substitution are rejected. A same-thread reentrant call
while initializing fails instead of blocking itself. The explicit loader is
retained for process lifetime. The bridge does not manage, copy, cache,
release or reinterpret provider handles. The provider retains responsibility
for OpenCL object lifetimes and concurrency. If initialization fails, it
fails closed for the rest of that process (restart after fixing the setup).
`clGetPlatformIDs` returns `CL_PLATFORM_NOT_FOUND_KHR` and a zero count;
other status-returning APIs return `CL_INVALID_OPERATION`; creation APIs
return NULL and set `errcode_ret` when provided. Other output parameters are
left untouched in this unavailable-provider case. Real provider failures,
including `CL_INVALID_BINARY`, are propagated unchanged. No synthetic success
is returned. The host fixture deliberately uses fake handles and is never a
deployable provider.

## Remaining gates

- Real Android NDK build and real Rusticl/ICD loader runtime tests.
- Confirm loader/provider namespace and discovery without using global Mali
  symlinks. Production SONAME/package collision handling remains unimplemented.
- Test embedded OpenCL source and invalid cached Mali binary fallback; preserve
  source and cache semantics and avoid silently rewriting vendor binaries.
- ToF camera tests on beyondx, d2s and d2x, performance and camera regressions.
- No Mesa, libdrm, vendor, kernel, device tree or core ROM changes in this batch.

## Android compile-only module

`libpanfrost_tof_opencl` uses the standard Android build system and the unchanged
Mesa headers. Its distinct SONAME does not collide with `libGLES_mali.so`. The
ARM64 module expects a separately built, verified ICD loader at
`/vendor/lib64/panfrost-tof/libOpenCL.so.1`. Nothing creates that directory or
packages an unverified provider. Do not redirect the ToF binary to this module
until real Rusticl and ICD dependency packaging, namespace discovery, OpenCL
source/cache and camera tests pass. The existing isolated test bridge and
original proprietary modules are unchanged.
