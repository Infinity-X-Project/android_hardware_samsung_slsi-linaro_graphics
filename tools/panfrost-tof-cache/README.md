# ToF source fallback and binary-cache validation

These are isolated source/cache tests, not a production camera change.
The existing [ToF bridge](../panfrost-mali-compat/) forwards CL_INVALID_BINARY unchanged.
Do not add guessed binary-to-source mappings to the bridge: the OpenCL binary
API receives no source or kernel name, and a blob may use runtime build options.
The supplied vendor implementations have their own source fallback path.

## Evidence from the supplied ELF64 blobs

beyondx SHA-256 157616f04c1da6b94db1dec5bf34cf5a69bac725f6e60faa3f1d16bb26317396:
AArch64 disassembly shows clCreateProgramWithBinary at 0xc5280, tests its
errcode at 0xc52a4, and calls source creation helper 0xc6294 on error
(call at 0xc52f8, clCreateProgramWithSource at 0xc6454). Build follows via
helper 0xc656c (clBuildProgram at 0xc65b4).

d2s/d2x SHA-256 8e2b2f49be2001438a662c3fc9c32d5deaef468bca64d2a92a3612a1ff322382:
The binaries are identical. clCreateProgramWithBinary at 0xcba28, status
read at 0xcba30 and error path at 0xcba78 lead to clCreateProgramWithSource
at 0xcbbfc; both paths converge at clBuildProgram at 0xcbcac. This is static
control-flow evidence, not an observed camera session. Both binary calls
pass NULL for binary_status and a real errcode pointer. The files reference
.cl.bin caches; the cache directory and actual build options are not proven.

Four source blocks/seven entry points on beyondx, five/ten on d2s/d2x.
The catalog records exact offsets, lengths, hashes and entry points. It does
not include proprietary source text. Extraction is local, read-only and
requires an exact known blob revision. The source slices exclude the trailing
0x01 separator. Clang CL1.2 syntax checks pass; d2s/d2x has original comma
operator and discarded const qualifier warnings. Do not alter these kernels.

## Host verification

```
bash test-host.sh /path/to/mesa
python3 extract-sources.py beyondx /path/to/libiu456_datapath_processor.so /tmp/tof-beyondx
for f in /tmp/tof-beyondx/*.cl; do clang -x cl -cl-std=CL1.2 -fsyntax-only "$f" || exit; done
```
Repeat extraction for d2s and d2x with their own original blobs. Output must
not exist. The test fixture is synthetic and must never be deployed.

## Isolated Android test (after building the provider and bridge)

```
CC=/path/to/ndk/bin/aarch64-linux-android35-clang \
 OPENCL_INCLUDE=/path/to/mesa/include bash build-probe.sh /tmp/tof-cache-probe
```
After verifying GPU computation with the [provider probe](../panfrost-tof/) and ICD discovery, copy the executable
and extracted source directory into a private test location. In a shell with
Bash (e.g. Termux), run the suite using the actual isolated bridge path and
chosen platform index. No global ICD or Mali symlinks should be changed.
```
bash run-suite.sh /private/tof-cache-probe /private/bridge/libGLES_mali.so gpu 0 /private/tof-beyondx '-cl-std=CL1.2'
```
Alternatively invoke the executable one block at a time from adb shell using
arguments: absolute bridge path, gpu (or cpu), platform index, source path,
build options (empty string for defaults), then names from kernels.tsv.
The example options are a test choice, not confirmed Samsung runtime options.
Use an explicitly selected platform and verify the provider is Rusticl/Panfrost;
the probe itself does not authenticate the GPU driver. CPU is an explicit
optional test, never a silent fallback. The suite checks invalid synthetic
binary rejection, compilation of the matching source, kernel creation, and
provider-native binary extraction and reload in the same context. Binary
buffers are bounded to 64 MiB; no cache files are written. A real vendor cache
file, camera invocation, kernel execution, numerical depth correctness,
performance, build options, persistent cache path and namespace behavior are not proven by this suite. Preserve vendor caches and do not
remove or overwrite any proprietary file. The suite does not alter the installed bridge or graphics stack.
