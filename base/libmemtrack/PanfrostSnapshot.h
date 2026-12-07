/* SPDX-License-Identifier: Apache-2.0 */
#pragma once

#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <sys/ioctl.h>
#include <sys/types.h>
#include <unistd.h>

namespace exynos_memtrack {
// Mirror of the local experimental kernel UAPI. This is an exact device-
// scoped native backing result when supported, NOT Android Memtrack PSS.
struct PanfrostNativeSnapshot {
    uint32_t version, size, pid, scope, count, flags;
    uint64_t bytes, reserved;
};
static_assert(sizeof(PanfrostNativeSnapshot) == 40);
static_assert(offsetof(PanfrostNativeSnapshot, bytes) == 24);
static_assert(offsetof(PanfrostNativeSnapshot, reserved) == 32);
constexpr uint32_t kSnapshotVersion = 1;
constexpr uint32_t kNativeResident = 1;
constexpr uint32_t kSnapshotComplete = 1;
constexpr uint32_t kSnapshotMaxObjects = 16;
constexpr unsigned long kNativeSnapshotIoctl = _IOWR('d', 0x4e, PanfrostNativeSnapshot);

// DRM_IOCTL_VERSION has a native-width layout; the DRM core translates
// the compat version ioctl. Check the driver before issuing a local ioctl
// number which could mean something different on another DRM device.
struct NativeDrmVersion {
    int major, minor, patch;
    size_t nameLen;
    char* name;
    size_t dateLen;
    char* date;
    size_t descLen;
    char* desc;
};
constexpr unsigned long kDrmVersionIoctl = _IOWR('d', 0, NativeDrmVersion);

static inline int queryPanfrostNativeSnapshot(int fd, uint64_t max,
                                               uint64_t* bytes, uint32_t* count) {
    if (fd < 0 || !bytes || !count)
        return -EINVAL;
    char name[16] = {};
    NativeDrmVersion v = {};
    v.nameLen = sizeof(name);
    v.name = name;
    int ret = ioctl(fd, kDrmVersionIoctl, &v);
    if (ret < 0)
        return -errno;
    if (ret != 0 || v.nameLen != sizeof("panfrost") - 1 ||
        memcmp(name, "panfrost", sizeof("panfrost") - 1))
        return -ENODEV;

    PanfrostNativeSnapshot data = {};
    data.version = kSnapshotVersion;
    data.size = sizeof(data);
    data.scope = kNativeResident;
    ret = ioctl(fd, kNativeSnapshotIoctl, &data);
    if (ret < 0)
        return -errno;
    if (ret != 0 || data.version != kSnapshotVersion || data.size != sizeof(data) ||
        data.pid != 0 || data.scope != kNativeResident || data.reserved != 0 ||
        data.flags != kSnapshotComplete || data.count > kSnapshotMaxObjects)
        return -EIO;
    const long pageSize = sysconf(_SC_PAGESIZE);
    if (pageSize <= 0 || data.bytes % static_cast<uint64_t>(pageSize) ||
        (data.count == 0 && data.bytes != 0) ||
        data.bytes / static_cast<uint64_t>(pageSize) < data.count)
        return -EIO;
    if (data.bytes > max)
        return -EOVERFLOW;
    *bytes = data.bytes;
    *count = data.count;
    return 0;
}
}  // namespace exynos_memtrack
