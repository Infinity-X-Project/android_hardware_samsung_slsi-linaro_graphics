# Panfrost tools

This directory contains the existing production ToF adapter sources and optional
host/device diagnostics. Keep diagnostic outputs outside the source tree.

| Tool directory | Role |
| --- | --- |
| [panfrost-mali-compat](panfrost-mali-compat/) | ToF OpenCL bridge sources, export map and private test builder |
| [panfrost-rusticl](panfrost-rusticl/) | Standalone Rusticl build and runtime staging |
| [panfrost-tof](panfrost-tof/) | OpenCL provider smoke probe |
| [panfrost-tof-cache](panfrost-tof-cache/) | Read-only source extraction and source/cache validation |
| [panfrost-tof-camera](panfrost-tof-camera/) | Private CPU/GPU provider and camera diagnostics |
| [panfrost-tof-stress](panfrost-tof-stress/) | Bounded synthetic OpenCL stress test |
| [panfrost-memtrack](panfrost-memtrack/README.md) | Memory-accounting diagnostics and host tests |

Production ToF packaging is defined in
`vendor/samsung/exynos9820-common/panfrost-tof-bridge`. It uses the bridge
filegroups here and the existing private Rusticl runtime. The diagnostic tools
are not required production packages. The existing Samsung Memtrack service
reads the kernel platform-device sysfs interface; the retained Linaro
accounting tools are not a replacement for that service.

The directory names are retained to avoid breaking existing scripts. No GPU
selection, HAL behavior, provider ABI or installed paths are changed by this
organization.
