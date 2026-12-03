/* SPDX-License-Identifier: Apache-2.0 */
#pragma once

#include <cerrno>
#include <sys/stat.h>

namespace exynos_memtrack {
// Missing optional legacy interfaces permit the existing fallback. A denied,
// malformed or failing interface does not: that can hide a backend failure.
static inline int probeDirectory(const char* path) {
    struct stat st = {};
    if (stat(path, &st) == 0) return S_ISDIR(st.st_mode) ? 1 : -ENOTDIR;
    const int error = errno;
    return error == ENOENT ? 0 : -error;
}
} // namespace exynos_memtrack
