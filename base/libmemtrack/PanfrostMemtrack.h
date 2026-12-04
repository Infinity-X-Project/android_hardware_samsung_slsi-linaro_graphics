/* SPDX-License-Identifier: Apache-2.0 */
#pragma once

#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <fcntl.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/system_properties.h>
#include <unistd.h>
#include "PanfrostMemtrackQuery.h"
#include "PanfrostMemtrackQueryShape.h"

namespace exynos_memtrack {
static_assert(sizeof(pfmt_record) == 16 && offsetof(pfmt_record, flags) == 8);
static_assert(sizeof(pfmt_query) == 224 && offsetof(pfmt_query, records) == 32);

// Product selection is authoritative even if property access is denied.
// Also recognize the existing read-only activation property in other builds.
// Never infer a backend from provider-node presence or fall back on error.
static inline bool panfrostSelected() {
#if defined(EXYNOS9820_PANFROST_MEMTRACK) && EXYNOS9820_PANFROST_MEMTRACK
    return true;
#else
    char value[PROP_VALUE_MAX] = {};
    return __system_property_get("ro.hardware.vulkan", value) > 0 &&
           strcmp(value, "panfrost") == 0;
#endif
}

static inline int validatePanfrostReply(const pfmt_query& q, pid_t pid,
                                        uint32_t type, uint64_t max) {
    const unsigned n = pfmt_count(type);
    if (!n || pid < 0 || q.version != PFMT_VERSION || q.size != sizeof(q) ||
        q.pid != static_cast<uint32_t>(pid) || q.type != type || q.count != n ||
        q.status != PFMT_COMPLETE || q.reserved[0] || q.reserved[1]) return -EIO;
    uint64_t total = 0;
    if (max > INT64_MAX) max = INT64_MAX;
    for (unsigned i = 0; i < PFMT_MAX_RECORDS; ++i) {
        const auto& r = q.records[i];
        if (r.reserved || (i < n ? r.flags != pfmt_flags(type, i) : r.flags != 0) ||
            (r.bytes && (i >= n || !pfmt_slot_permitted(q.pid, type, i)))) return -EIO;
        if (r.bytes > max - total) return -EOVERFLOW;
        total += r.bytes;
    }
    if (n == PFMT_MAX_RECORDS) {
        for (unsigned i = 0; i < 4; ++i) {
            if (q.records[i + 8].bytes && (q.records[i].bytes || q.records[i + 4].bytes))
                return -EIO;
        }
    }
    return 0;
}

static inline int queryPanfrostMemory(pid_t pid, uint32_t type, uint64_t max,
                                      pfmt_query* result) {
    if (!result || pid < 0) return -EINVAL;
    if (!pfmt_count(type)) return -ENODEV;
    pfmt_query q = {};
    q.version = PFMT_VERSION;
    q.size = sizeof(q);
    q.pid = static_cast<uint32_t>(pid);
    q.type = type;
    // The PID-zero non-GL result is defined by the Android interface itself.
    if (!pid && type != PFMT_GL) {
        q.count = pfmt_count(type);
        q.status = PFMT_COMPLETE;
        for (unsigned i = 0; i < q.count; ++i) q.records[i].flags = pfmt_flags(type, i);
    } else {
        int fd = open("/dev/panfrost_memtrack", O_RDONLY | O_CLOEXEC | O_NOFOLLOW);
        if (fd < 0) return -errno;
        struct stat st = {};
        int ret = fstat(fd, &st);
        if (ret < 0) ret = -errno;
        else if (!S_ISCHR(st.st_mode)) ret = -ENODEV;
        else {
            ret = ioctl(fd, PFMT_QUERY, &q);
            if (ret < 0) ret = -errno;
            else if (ret) ret = -EIO;
        }
        if (close(fd) && !ret) ret = -errno;
        if (ret) return ret;
    }
    const int ret = validatePanfrostReply(q, pid, type, max);
    if (!ret) *result = q;
    return ret;
}
} // namespace exynos_memtrack
