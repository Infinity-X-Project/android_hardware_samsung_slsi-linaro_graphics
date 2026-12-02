# ToF compute stress and validation gate

Batch 6 adds a standalone synthetic OpenCL stress test. No production driver,
HAL, vendor blobs, or previous batch files are changed. It repeatedly creates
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

Use Batch 5 to prepare and deploy a separate, matching private provider bundle.
Review the provider and loader identity and test Batch 5 first. Confirm loader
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
2. Run Batch 5 and this stress probe on each selected provider and device;
   retain output and compare kernel profiling, thermal, and memory diagnostics.
3. Compare real ToF depth/portrait, preview, recording, switching, suspend,
   repeated open/close against stock on beyondx, d2s and d2x. Use identical
   scene, lighting, distance and capture mode; record numerical depth error,
   frame latency, failures, thermal state and memory over repeated sessions.
4. Exercise source fallback with real Samsung blobs and provider caches in a
   verified private namespace. Never silently fall back to CPU or fake GPU.
5. Only consider production integration after these gates pass; a synthetic
   workload pass is not evidence of real ToF compatibility. Retain Mali as
   baseline until a candidate can be validated. The main kernel bring-up can
   proceed independently on the dedicated branch while these gates stay open.
