/* SPDX-License-Identifier: Apache-2.0 */
#pragma once

#include <cerrno>
#include <climits>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <sstream>
#include <string>
#include <unordered_set>

#include "TraceMemory.h"

namespace exynos_memtrack {
// The existing Samsung sysfs format is not a Panfrost ownership provider.
// Parse it identically for both HALs; no fallback to estimated fdinfo shares.
static inline int readGpuMemory(FILE* fp, pid_t pid, uint64_t max, uint64_t* out) {
    if (!fp || pid < 0 || !out)
        return -EINVAL;
    char line[1024];
    uint64_t bytes = 0;
    bool found = false, sawRow = false;
    size_t lines = 0;
    std::unordered_set<uint64_t> seen;
    while (fgets(line, sizeof(line), fp)) {
        if (++lines > 32768)
            return -E2BIG;
        if (!strchr(line, '\n'))
            return -EIO;
        std::istringstream row(line);
        std::string tag, owner, size, trailing;
        if (!(row >> tag) || tag != "pid:")
            continue;
        uint64_t parsedPid, parsedSize;
        if (!(row >> owner >> size) || (row >> trailing) ||
            !parseUnsigned(owner.data(), owner.size(), 10, INT_MAX, &parsedPid) ||
            !parseUnsigned(size.data(), size.size(), 10, UINT64_MAX, &parsedSize))
            return -EIO;
        if (!seen.insert(parsedPid).second)
            return -EIO;
        sawRow = true;
        if (parsedPid != static_cast<uint64_t>(pid))
            continue;
        if (found)
            return -EIO;
        if (parsedSize > max)
            return -EOVERFLOW;
        found = true;
        bytes = parsedSize;
    }
    if (ferror(fp))
        return -EIO;
    // An empty/unknown schema is not proof of zero usage. PID zero is a
    // special total query and requires an explicit provider record.
    if (!sawRow || (pid == 0 && !found))
        return -ENOTSUP;
    *out = bytes;
    return 0;
}

static inline int queryGpuMemory(pid_t pid, uint64_t max, uint64_t* out) {
    if (pid < 0 || !out)
        return -EINVAL;
    FILE* fp = fopen("/sys/kernel/gpu/mem_info", "re");
    if (!fp)
        return -errno;
    uint64_t bytes = 0;
    int ret = readGpuMemory(fp, pid, max, &bytes);
    if (fclose(fp) && !ret) ret = -EIO;
    if (!ret) *out = bytes;
    return ret;
}
}  // namespace exynos_memtrack
