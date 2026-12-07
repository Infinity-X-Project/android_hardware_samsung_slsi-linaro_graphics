# ToF OpenCL compatibility bridge

The production module is an OpenCL-only adapter for the proprietary ToF camera
pipeline on beyondx, d2s and d2x. It preserves the `libGLES_mali.so` SONAME
required by the camera blobs and forwards the 39 imported OpenCL functions to
Rusticl. It is not an EGL/GLES/Vulkan driver, does not translate proprietary
compute binaries, and does not select the GPU driver.

## Android module

The bridge is built by vendor/samsung/exynos9820-common/panfrost-tof-bridge as
`libGLES_mali` (the SONAME the ToF blob links on the Panfrost branch, where no
Mali library exists). It binds to the packaged Khronos ICD loader
`/vendor/lib64/panfrost-rusticl/libOpenCL.so` and, with `TOF_RUNTIME_DIR` set,
first loads the provider's private dependencies from that directory by
absolute path. The camera provider sets `RUSTICL_ENABLE=panfrost` and
`OCL_ICD_VENDORS=/vendor/etc/panfrost-rusticl/icd`. Host tests and
build-bridge.py build without `TOF_RUNTIME_DIR` and are unchanged.

## Private build and host tests

Run the host-only tests (synthetic provider, no GPU):

```sh
bash test-host.sh /path/to/mesa
```

After building and staging the real Android Rusticl provider and compatible
ICD loader with [Rusticl build and staging](../panfrost-rusticl/), build against the same Mesa headers and target ABI:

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
Do not install this private test output in `/vendor/lib64`, `/vendor/lib`,
or globally configure ICD files. Production installation uses the Android
module above. Actual device test commands depend on the selected ICD loader's
private provider discovery mechanism and Android linker namespace policy;
these are not verified here. Validate the provider with the [OpenCL probe](../panfrost-tof/) and
its isolated loader setup before exercising the proprietary stack in a private test. Both actual ToF implementations in the supplied archives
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

## Runtime validation

- Verify the packaged Android loader/provider namespace and discovery.
- Test embedded OpenCL source and invalid cached Mali binary fallback without
  rewriting vendor binaries or deleting camera caches.
- Exercise ToF camera operation, performance and camera regressions on beyondx,
  d2s and d2x. Host fixtures do not establish camera correctness.

The private tools are not production installers.
