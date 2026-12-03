/* SPDX-License-Identifier: Apache-2.0 */
#pragma once

#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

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
} // namespace exynos_memtrack
