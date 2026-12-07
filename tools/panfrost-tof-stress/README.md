# ToF compute stress and validation gate

This standalone synthetic OpenCL stress test does not modify the production
driver, HAL or vendor blobs. It repeatedly creates
and releases contexts, queues, programs, kernels, buffers and events, fills and
copies buffers, runs a kernel, waits for events, verifies every output element,
and checks event profiling intervals and release return codes. It stops on the
first error. Work is bounded (two GPU buffers plus one host buffer, each at most
4 MiB; at most 10,000 dispatches). The probe does not measure camera algorithms,
image-kernel correctness, concurrent callers or long-term memory leaks. Event
latency is kernel time only, not total camera frame latency.

## Device test

Build an ARM64 Android executable with a real NDK compiler and the supplied Mesa
headers; use a fresh host output directory. Example (replace paths):

```
bash build-stress.sh /path/to/mesa /path/to/aarch64-linux-android35-clang /tmp/tof-stress
adb -s SERIAL shell 'test ! -e /data/local/tmp/tof-stress'
adb -s SERIAL push /tmp/tof-stress /data/local/tmp/tof-stress
```

Use the [private camera test tools](../panfrost-tof-camera/) to prepare and
deploy a separate, matching provider bundle. Review provider and loader
identity and run those tests first. Confirm loader
ICD isolation before setting the following flag; it is an operator assertion,
not an automatic isolation check. For CPU testing:

```
adb -s SERIAL shell 'TOF_PRIVATE_ICD_CONFIRMED=yes bash /data/local/tmp/tof-stress/run-stress.sh /data/local/tmp/tof-candidate cpu 0 10 100 65536'
```

For GPU testing, additionally set TOF_PANFROST_OWNER_CONFIRMED=yes and replace
cpu with gpu only after verifying Panfrost exclusively owns G3D. The script
rejects a visible /dev/mali0; absence alone does not prove ownership. Requires
bash, sha256sum and timeout with kill-after on device. If unavailable, stop;
do not run the unbounded executable. Use a cool device and stop if overheating
or unstable. No root, remount, SELinux change, or camera cache modification.

## Release gates (all pending real device evidence)

1. Actual Android cross-build of provider, loader, bridge and probes; verify
   ABI, dependency closure, namespaces, and selected device identity.
2. Run the private camera tests and this stress probe on each selected provider and device;
   retain output and compare kernel profiling, thermal, and memory diagnostics.
3. Compare real ToF depth/portrait, preview, recording, switching, suspend,
   repeated open/close against stock on beyondx, d2s and d2x. Use identical
   scene, lighting, distance and capture mode; record numerical depth error,
   frame latency, failures, thermal state and memory over repeated sessions.
4. Exercise source fallback with real Samsung blobs and provider caches in a
   verified private namespace. Never silently fall back to CPU or fake GPU.
5. A synthetic workload pass is not evidence of real ToF compatibility.
   Compare the existing Panfrost implementation against a separate known
   stock baseline when available; do not switch or replace the active stack.
