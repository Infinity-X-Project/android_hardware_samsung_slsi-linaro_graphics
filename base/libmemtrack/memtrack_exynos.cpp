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
#include <sys/types.h>
#include <sys/stat.h>
#include <unistd.h>

#include <hardware/memtrack.h>

#include "memtrack_exynos.h"
#include "BackendProbe.h"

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

