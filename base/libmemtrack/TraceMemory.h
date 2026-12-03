/* SPDX-License-Identifier: Apache-2.0 */
#pragma once

#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <fcntl.h>
#include <sys/ioctl.h>
#include <sys/types.h>
#include <unistd.h>

namespace exynos_memtrack {
// Keep the existing native-width ioctl ABI. This is not a new kernel ABI.
struct TraceMemory {
    uint32_t version, pid, count, type;
    uint32_t *flags, *size_in_bytes;
    uint32_t reserved[2];
};
constexpr size_t kTraceRecords = 4;
constexpr unsigned long kGetMemory = _IOWR('t', 0, TraceMemory);

// The returned values are meaningful only when the existing provider has
// populated the entire requested response. Do not publish partial results.
static inline int queryTrace(pid_t pid, uint32_t type, size_t count,
                             const uint32_t *requested, uint32_t *result) {
    if (pid < 0 || count == 0 || count > kTraceRecords || !requested || !result)
        return -EINVAL;
    uint32_t flags[kTraceRecords] = {}, sizes[kTraceRecords] = {};
    for (size_t i = 0; i < count; ++i) flags[i] = requested[i];
    TraceMemory data = {};
    data.pid = static_cast<uint32_t>(pid);
    data.type = type;
    data.count = static_cast<uint32_t>(count);
    data.flags = flags;
    data.size_in_bytes = sizes;
    int fd = open("/dev/dmabuf_trace", O_RDONLY | O_CLOEXEC);
    if (fd < 0) return -errno;
    const int ret = ioctl(fd, kGetMemory, &data);
    const int saved = errno;
    close(fd);
    if (ret < 0) return -saved;
    if (ret != 0 || data.count != count || data.pid != static_cast<uint32_t>(pid) ||
        data.type != type || data.flags != flags || data.size_in_bytes != sizes)
        return -EIO;
    for (size_t i = 0; i < count; ++i)
        if (flags[i] != requested[i]) return -EIO;
    for (size_t i = 0; i < count; ++i) result[i] = sizes[i];
    return 0;
}

static inline bool parseUnsigned(const char *s, size_t len, unsigned base,
                                 uint64_t max, uint64_t *out) {
    if (!s || !out || !len || (base != 10 && base != 16)) return false;
    size_t i = 0;
    if (base == 16 && len >= 2 && s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) i = 2;
    if (i == len) return false;
    uint64_t value = 0;
    for (; i < len; ++i) {
        const char ch = s[i];
        unsigned digit;
        if (ch >= '0' && ch <= '9') digit = ch - '0';
        else if (ch >= 'a' && ch <= 'f') digit = ch - 'a' + 10;
        else if (ch >= 'A' && ch <= 'F') digit = ch - 'A' + 10;
        else return false;
        if (digit >= base || value > max / base ||
            (value == max / base && digit > max % base)) return false;
        value = value * base + digit;
    }
    *out = value;
    return true;
}
} // namespace exynos_memtrack
