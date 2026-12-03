/*
 * Copyright (C) 2013 The Android Open Source Project
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *      http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include <cerrno>
#include <cstdio>
#include <cstring>
#include <cstdint>
#include <dirent.h>
#include <fcntl.h>
#include <string>
#include <unistd.h>

#include <hardware/memtrack.h>

#include "memtrack_exynos.h"
#include "MaliMemory.h"

static const struct memtrack_record record_templates[] = {
    {
        .flags = MEMTRACK_FLAG_SMAPS_ACCOUNTED |
                 MEMTRACK_FLAG_PRIVATE |
                 MEMTRACK_FLAG_NONSECURE,
    },
    {
        .flags = MEMTRACK_FLAG_SMAPS_UNACCOUNTED |
                 MEMTRACK_FLAG_PRIVATE |
                 MEMTRACK_FLAG_NONSECURE,
    },
};

int mali_memtrack_get_memory(pid_t pid, int __unused type,
                             struct memtrack_record *records,
                             size_t *num_records)
{
    if (!num_records || pid < 0 || (*num_records && !records)) return -EINVAL;
    constexpr size_t count = sizeof(record_templates) / sizeof(record_templates[0]);
    const size_t allocated = *num_records < count ? *num_records : count;
    *num_records = count;
    if (!allocated) return 0;

    const std::string prefix = std::to_string(pid) + "_";
    DIR* dir = opendir("/d/mali/mem/");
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
        ret = exynos_memtrack::readMaliMemory(fp, &value);
        if (fclose(fp) && !ret) ret = -EIO;
        if (ret) break;
        if (value > SIZE_MAX - bytes) { ret = -EOVERFLOW; break; }
        bytes += value;
    }
    if (closedir(dir) && !ret) ret = -EIO;
    if (ret) return ret;
    // PID zero is a total query, not proof of no GPU usage from an empty scan.
    if (!pid && !profiles) return -ENOTSUP;
    memcpy(records, record_templates, allocated * sizeof(*records));
    records[0].size_in_bytes = 0;
    if (allocated > 1) records[1].size_in_bytes = static_cast<size_t>(bytes);
    return 0;
}
