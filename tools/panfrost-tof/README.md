# ToF OpenCL provider probe

Opt-in diagnostic only. Does not install any library, change the GPU driver, or
modify camera configuration. Build with a trusted Android NDK compiler and the
CL headers from the supplied Mesa checkout. Example on Linux build host:

```sh
CC=/path/to/ndk/toolchains/llvm/prebuilt/linux-x86_64/bin/aarch64-linux-android35-clang \
OPENCL_INCLUDE=/path/to/mesa/include \
./build-probe.sh /tmp/panfrost-tof-probe
adb push /tmp/panfrost-tof-probe /data/local/tmp/panfrost-tof-probe
adb shell chmod 755 /data/local/tmp/panfrost-tof-probe
```

On a device still running the stock Mali kernel driver, locate the real library
with `adb shell find /vendor/lib64 -name libGLES_mali.so`. Run the probe with its
actual absolute path, e.g.:

```sh
adb shell 'timeout 60 /data/local/tmp/panfrost-tof-probe /vendor/lib64/egl/libGLES_mali.so'
```

A shell linker namespace or SELinux failure is a diagnostic, not proof of GPU
incompatibility. Do not weaken SELinux, change namespaces globally or run an
untrusted provider. On a later Panfrost build, run against its real OpenCL
provider instead (with Panfrost enabled in Rusticl if required). Do not load
Mali against Panfrost. Keep the timeout. A pass demonstrates a small buffer
compute workload and RGBA float image allocation, not the actual ToF kernels,
image sampling, cache compatibility, camera namespace access or depth accuracy.
The probe never invokes a proprietary ToF entry point or touches camera caches.
Exit codes: 0 smoke test passed, 1 failed, 2 invalid arguments. No system
changes are needed; remove the executable from /data/local/tmp when finished.
