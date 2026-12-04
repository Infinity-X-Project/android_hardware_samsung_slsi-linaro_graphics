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

#include <cstring>
#include <cerrno>
#include <climits>
#include <sys/types.h>
#include <sys/stat.h>
#include <unistd.h>

#include <hardware/memtrack.h>

#include "memtrack_exynos.h"
#include "BackendProbe.h"
#include "PanfrostMemtrack.h"

static_assert(MEMTRACK_TYPE_OTHER == PFMT_OTHER);
static_assert(MEMTRACK_TYPE_GL == PFMT_GL);
static_assert(MEMTRACK_TYPE_GRAPHICS == PFMT_GRAPHICS);
static_assert(MEMTRACK_TYPE_MULTIMEDIA == PFMT_MULTIMEDIA);
static_assert(MEMTRACK_TYPE_CAMERA == PFMT_CAMERA);
static_assert(MEMTRACK_FLAG_SMAPS_UNACCOUNTED == PFMT_UNACCOUNTED);
static_assert(MEMTRACK_FLAG_SHARED_PSS == PFMT_SHARED_PSS);
static_assert(MEMTRACK_FLAG_PRIVATE == PFMT_PRIVATE);
static_assert(MEMTRACK_FLAG_SYSTEM == PFMT_SYSTEM);
static_assert(MEMTRACK_FLAG_DEDICATED == PFMT_DEDICATED);
static_assert(MEMTRACK_FLAG_NONSECURE == PFMT_NONSECURE);
static_assert(MEMTRACK_FLAG_SECURE == PFMT_SECURE);

int exynos_memtrack_init(const struct memtrack_module __unused *module)
{
    return 0;
}

int exynos_memtrack_get_memory(const struct memtrack_module __unused *module,
                                pid_t pid,
                                int type,
                                struct memtrack_record *records,
                                size_t *num_records)
{
    if (!num_records || pid < 0 || (*num_records && !records)) return -EINVAL;

    if (exynos_memtrack::panfrostSelected()) {
        const auto kind = static_cast<uint32_t>(type);
        if (type < MEMTRACK_TYPE_OTHER || type >= MEMTRACK_NUM_TYPES) return -ENODEV;
        const size_t count = pfmt_count(kind);
        if (!count) return -ENODEV;
        const size_t allocated = *num_records < count ? *num_records : count;
        if (!allocated) {
            *num_records = count;
            return 0;
        }
        pfmt_query response = {};
        const int ret = exynos_memtrack::queryPanfrostMemory(pid, kind, SSIZE_MAX, &response);
        if (ret) return ret == -ENOENT || ret == -ENOTTY || ret == -ENOTSUP ? -ENODEV : ret;
        for (size_t i = 0; i < allocated; ++i) {
            records[i].size_in_bytes = static_cast<size_t>(response.records[i].bytes);
            records[i].flags = response.records[i].flags;
        }
        *num_records = count;
        return 0;
    }

    using exynos_memtrack::probeDirectory;
    switch (type) {
        case MEMTRACK_TYPE_GL: {
            const int mali = probeDirectory("/d/mali/mem");
            if (mali < 0) return mali;
            if (mali) return mali_memtrack_get_memory(pid, type, records, num_records);
            const int sgpu = probeDirectory("/sys/kernel/gpu");
            if (sgpu < 0) return sgpu;
            if (sgpu) return sgpu_memtrack_get_memory(pid, type, records, num_records);
            // No validated Panfrost PSS provider is available.
            return -ENODEV;
        }
        case MEMTRACK_TYPE_GRAPHICS: {
            const int ion = probeDirectory("/d/ion/clients");
            if (ion < 0) return ion;
            if (ion) return ion_memtrack_get_memory(pid, type, records, num_records);
            return dmabuf_memtrack_get_memory(pid, type, records, num_records);
        }
        default:
            return dmabuf_memtrack_get_memory(pid, type, records, num_records);
    }

}

static struct hw_module_methods_t memtrack_module_methods = {
    .open = NULL,
};

struct memtrack_module HAL_MODULE_INFO_SYM = {
    .common = {
        .tag = HARDWARE_MODULE_TAG,
        .module_api_version = MEMTRACK_MODULE_API_VERSION_0_1,
        .hal_api_version = HARDWARE_HAL_API_VERSION,
        .id = MEMTRACK_HARDWARE_MODULE_ID,
        .name = "Exynos Memory Tracker HAL",
        .author = "The Android Open Source Project",
        .methods = &memtrack_module_methods,
    },

    .init = exynos_memtrack_init,
    .getMemory = exynos_memtrack_get_memory,
};

