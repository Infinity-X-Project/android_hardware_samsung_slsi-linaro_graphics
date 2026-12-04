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

    uint64_t bytes = 0;
    int ret = exynos_memtrack::queryMaliMemory(pid, SIZE_MAX, &bytes);
    if (ret) return ret;
    memcpy(records, record_templates, allocated * sizeof(*records));
    records[0].size_in_bytes = 0;
    if (allocated > 1) records[1].size_in_bytes = static_cast<size_t>(bytes);
    return 0;
}
