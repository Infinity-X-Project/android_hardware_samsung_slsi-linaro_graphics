/* SPDX-License-Identifier: Apache-2.0 */
#pragma once

#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <dirent.h>
#include <fcntl.h>
#include <unistd.h>

#include "TraceMemory.h"

namespace exynos_memtrack {
// Keep the legacy DDK's total-minus-native-buffer convention, but do not
// publish partial, overflowed or malformed profiles as successful results.
static inline int readMaliMemory(FILE* fp, uint64_t* out) {
    if (!fp || !out) return -EINVAL;
    constexpr char nativePrefix[] = "Channel: Native Buffer (Total memory:";
    constexpr char totalPrefix[] = "Total allocated memory:";
    char line[1024];
    size_t lines = 0;
    uint64_t total = 0, native = 0;
    bool sawTotal = false, sawNative = false;
    while (fgets(line, sizeof(line), fp)) {
        if (++lines > 32768) return -E2BIG;
        if (!strchr(line, '\n')) return -EIO;
        std::string row(line);
        const auto first = row.find_first_not_of(" \t\r\n");
        if (first == std::string::npos) continue;
        row.erase(0, first);
        row.erase(row.find_last_not_of(" \t\r\n") + 1);
        bool isNative = row.compare(0, sizeof(nativePrefix) - 1, nativePrefix) == 0;
        bool isTotal = row.compare(0, sizeof(totalPrefix) - 1, totalPrefix) == 0;
        if (!isNative && !isTotal) continue;
        if ((isNative && sawNative) || (isTotal && sawTotal)) return -EIO;
        row.erase(0, isNative ? sizeof(nativePrefix) - 1 : sizeof(totalPrefix) - 1);
        if (isNative) {
            if (row.empty() || row.back() != ')') return -EIO;
            row.pop_back();
        }
        auto begin = row.find_first_not_of(" \t");
        if (begin == std::string::npos) return -EIO;
        auto end = row.find_last_not_of(" \t");
        uint64_t value;
        if (!parseUnsigned(row.data() + begin, end - begin + 1, 10, UINT64_MAX, &value)) return -EIO;
        if (isNative) { native = value; sawNative = true; }
        else { total = value; sawTotal = true; }
    }
    if (ferror(fp) || !sawTotal || native > total) return -EIO;
    *out = total - native;
    return 0;
}
// The legacy and AIDL services use exactly the same bounded profile reader.
// Keep the path argument internal for reproducible host tests. No fallback on
// malformed or denied profiles, and no zero total inferred for PID zero.
static inline int queryMaliMemoryAt(const char* path, pid_t pid, uint64_t max,
                                    uint64_t* out) {
    if (!path || pid < 0 || !out) return -EINVAL;
    const std::string prefix = std::to_string(pid) + "_";
    DIR* dir = opendir(path);
    if (!dir) return -errno;
    uint64_t bytes = 0;
    size_t profiles = 0, entries = 0;
    int ret = 0;
    // Per-request state; no shared filename buffer or silent truncation.
    for (;;) {
        errno = 0;
        const struct dirent* entry = readdir(dir);
        if (!entry) { if (errno) ret = -errno; break; }
        if (++entries > 131072) { ret = -E2BIG; break; }
        if (strncmp(entry->d_name, prefix.c_str(), prefix.size())) continue;
        if (++profiles > 256) { ret = -E2BIG; break; }
        int client = openat(dirfd(dir), entry->d_name, O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NOFOLLOW);
        if (client < 0) { ret = -errno; break; }
        int fd = openat(client, "mem_profile", O_RDONLY | O_CLOEXEC | O_NOFOLLOW);
        int saved = errno;
        close(client);
        if (fd < 0) { ret = -saved; break; }
        FILE* fp = fdopen(fd, "r");
        if (!fp) { ret = -errno; close(fd); break; }
        uint64_t value = 0;
        ret = readMaliMemory(fp, &value);
        if (fclose(fp) && !ret) ret = -EIO;
        if (ret) break;
        if (value > max - bytes) { ret = -EOVERFLOW; break; }
        bytes += value;
    }
    if (closedir(dir) && !ret) ret = -EIO;
    if (ret) return ret;
    // PID zero is a total query, not proof of no GPU usage from an empty scan.
    if (!pid && !profiles) return -ENOTSUP;
    *out = bytes;
    return 0;
}

static inline int queryMaliMemory(pid_t pid, uint64_t max, uint64_t* out) {
    return queryMaliMemoryAt("/d/mali/mem/", pid, max, out);
}
} // namespace exynos_memtrack
