# Panfrost memory-accounting diagnostics

These existing host and device tools inspect memory accounting independently
of the Samsung AIDL Memtrack service selected by the Exynos9820 product.
They are not production HAL packages and are not a replacement for that service.

| Tool | Responsibility |
| --- | --- |
| `fdinfo-audit.py` | Inspect GPU fdinfo accounting |
| `bo-accounting.py` | Inspect buffer-object accounting |
| `alias-reconcile.py` | Reconcile backing aliases |
| `import-reconcile.py` | Reconcile imported backing |
| `mapping-reconcile.py` | Reconcile mappings |
| `ownership-reconcile.py` | Reconcile ownership captures |
| `residency-reconcile.py` | Reconcile residency captures |
| `native-snapshot.cpp` | Query the local native snapshot interface |
| `tests/` | Standalone parser, reconciliation and snapshot tests |

The Linaro `base/libmemtrack` code retains its own legacy HAL and optional
local kernel interface probes. The supplied production Samsung service
reads `total_gpu_mem` and `dma_buf_gpu_mem` from platform-device sysfs.
These interfaces are distinct; a diagnostic snapshot is not proof of Android
PSS accounting or of kernel support for the local snapshot ioctl.

Keep captures and generated binaries outside the source checkout. Existing
commands, data schemas, error messages and file locations are retained.
Historical test or capture names may be required by existing fixtures.
