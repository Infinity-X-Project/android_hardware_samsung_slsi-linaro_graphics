# Isolated ToF camera and CPU candidate integration

These tools supply a real ARM64 llvmpipe/Rusticl build recipe, an explicitly
selected CPU/GPU compute probe, a private test bundle assembler, a bounded
runtime suite and read-only camera diagnostics. It does not enable CPU fallback
in Samsung's camera HAL or replace any active library. The vendor packages for
beyondx, d2s and d2x contain `libTOFProc_interface` and
`libiu456_datapath_processor` under vendor/lib64. The common camera policy
already grants access to gpu_device; this is not proof of DRM access or of
loader namespace compatibility. The private tests do not modify production camera code or policy.

## CPU candidate

Use the same Android target LLVM/Clang, Rust, SPIR-V and libclc prerequisites
as the [Rusticl build tools](../panfrost-rusticl/), with an ARM64 cross file. Build separately from the GPU provider:

```
python3 build-cpu.py --mesa /path/mesa --cross /path/arm64.ini \
  --native /path/host.ini --api 35 --output /tmp/tof-cpu-build
```

The supplied Mesa snapshot accepts `llvmpipe` as a Gallium driver but does
not list it among default Rusticl enabled-driver choices. The private runtime
explicitly sets RUSTICL_ENABLE=llvmpipe; never fake the OpenCL GPU device type.
Real Android cross-build and CPU runtime availability remain untested. Stage
its resulting library and compatible loader with the Rusticl staging tool; build a matching
[ToF bridge](../panfrost-mali-compat/) with the exact private directory. Do not mix the CPU and GPU
bundles. CPU is an experimental alternative, not a transparent fallback;
Samsung may request CL_DEVICE_TYPE_GPU only or rely on GPU latency. Never
retry on CPU inside the HAL, fake a GPU, or suppress a real provider error.

## Prepare and run private tests

For the chosen actual device and separately built provider:

```
python3 prepare.py --bundle /tmp/staged-arm64 --bridge /tmp/bridge-arm64 \
  --mesa /path/mesa --cc /path/aarch64-linux-android35-clang \
  --device beyondx --blob /path/libiu456_datapath_processor.so \
  --device-dir /data/local/tmp/tof-candidate --output /tmp/tof-candidate
```

Use a fresh private path and push that directory with adb; ensure the target
path does not already exist. The expected bridge loader path must match.
The loader implementation must explicitly support OCL_ICD_FILENAMES and
OCL_ICD_VENDORS (e.g. a compatible Khronos ICD loader build). This is an
operator prerequisite, not a verified feature of the staged binary. Inspect
loader discovery and platform identity; private environment settings do not
prove that a loader ignores all global ICD sources. Never run a GPU candidate
until Panfrost is the sole owner of G3D. A CPU candidate can be tested separately
without binding Panfrost, if the selected loader really uses the CPU provider.
Run from an Android shell with bash, getprop, timeout and sha256sum (Termux
may not have permission to access /data/local/tmp; do not change SELinux):

```
TOF_PRIVATE_ICD_CONFIRMED=yes bash /data/local/tmp/tof-candidate/run-private.sh \
  /data/local/tmp/tof-candidate cpu 0 '-cl-std=CL1.2'
```

Use `gpu` for the GPU-only bundle. The explicit platform must contain exactly
one device of the requested type. The test checks all 39 imports, actual simple
buffer computation, image allocation, and the [source/cache suite](../panfrost-tof-cache/).
The cache probe tests compilation and kernel creation, not ToF execution.
Each process is bounded by timeout; no vendor cache is modified. Verify the
printed provider/device identity separately. A pass is not camera activation.

## Camera test baseline and later candidate

On the build host with adb and the chosen serial, manually exercise rear/front
preview, photo, video, depth/portrait modes, camera switching, close/reopen,
background/foreground and suspend/resume. Capture diagnostics after each phase:

```
bash capture-camera.sh /tmp/tof-stock-baseline SERIAL baseline
bash capture-camera.sh /tmp/tof-panfrost-candidate SERIAL candidate
```

Compare camera availability, crashes, dropped frames, depth accuracy against
known scenes, latency, memory, thermal and power. These diagnostics do not
measure accuracy or prove successful ToF execution. Keep original camera
cache and vendor libraries untouched. The private test results do not establish production GPU/CPU compute, namespace
isolation or actual ToF workload correctness. No system remount, root, vendor changes or SELinux bypass.
