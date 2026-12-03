/*
 * Copyright (C) 2021 The Android Open Source Project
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

#include <fcntl.h>
#include <cerrno>
#include <cstdint>
#include <climits>
#include <cstring>
#include <fstream>
#include <sstream>
#include <stdlib.h>
#include <string>
#include <sys/stat.h>
#include <sys/ioctl.h>

#include "Memtrack.h"
#include "../libmemtrack/TraceMemory.h"
#include "../libmemtrack/GpuMemory.h"

#include <sys/types.h>
#include <dirent.h>

namespace aidl {
namespace android {
namespace hardware {
namespace memtrack {

#define ARRAY_SIZE(x) (sizeof(x)/sizeof(x[0]))
#define min(x, y) ((x) < (y) ? (x) : (y))

static const uint32_t available_flags[] = {
    MemtrackRecord::FLAG_SMAPS_UNACCOUNTED | MemtrackRecord::FLAG_SHARED_PSS | MemtrackRecord::FLAG_SYSTEM | MemtrackRecord::FLAG_NONSECURE,
    MemtrackRecord::FLAG_SMAPS_UNACCOUNTED | MemtrackRecord::FLAG_SHARED_PSS | MemtrackRecord::FLAG_DEDICATED | MemtrackRecord::FLAG_NONSECURE,
    MemtrackRecord::FLAG_SMAPS_UNACCOUNTED | MemtrackRecord::FLAG_SHARED_PSS | MemtrackRecord::FLAG_SYSTEM | MemtrackRecord::FLAG_SECURE,
    MemtrackRecord::FLAG_SMAPS_UNACCOUNTED | MemtrackRecord::FLAG_SHARED_PSS | MemtrackRecord::FLAG_DEDICATED | MemtrackRecord::FLAG_SECURE,
};

static uint32_t sgpu_available_flags[] = {
    MemtrackRecord::FLAG_SMAPS_ACCOUNTED | MemtrackRecord::FLAG_PRIVATE | MemtrackRecord::FLAG_NONSECURE,
    MemtrackRecord::FLAG_SMAPS_UNACCOUNTED | MemtrackRecord::FLAG_PRIVATE | MemtrackRecord::FLAG_NONSECURE,
};

static int getDmaBufMem(pid_t pid, std::vector<MemtrackRecord>* out) {
    constexpr size_t count = ARRAY_SIZE(available_flags);
    uint32_t sizes[count] = {};
    int ret = exynos_memtrack::queryTrace(pid, static_cast<uint32_t>(MemtrackType::GRAPHICS),
                                         count, available_flags, sizes);
    if (ret) return ret;
    for (size_t i = 0; i < count; ++i) {
        MemtrackRecord record = {
            .flags = static_cast<int32_t>(available_flags[i]),
            .sizeInBytes = static_cast<int64_t>(sizes[i]),
        };
        out->emplace_back(record);
    }
    return 0;
}

static int getGpuMem(pid_t pid, std::vector<MemtrackRecord>* _aidl_return) {
    uint64_t bytes = 0;
    int ret = exynos_memtrack::queryGpuMemory(pid, INT64_MAX, &bytes);
    if (ret) return ret;
    for (size_t i = 0; i < ARRAY_SIZE(sgpu_available_flags); ++i) {
        MemtrackRecord record = {
            .flags = static_cast<int32_t>(sgpu_available_flags[i]),
            .sizeInBytes = i == 0 ? 0 : static_cast<int64_t>(bytes),
        };
        _aidl_return->emplace_back(record);
    }
    return 0;
}

ndk::ScopedAStatus Memtrack::getMemory(int pid, MemtrackType type,
                                       std::vector<MemtrackRecord>* _aidl_return) {
    if (pid < 0) {
        return ndk::ScopedAStatus(AStatus_fromExceptionCode(EX_ILLEGAL_ARGUMENT));
    }
    if (type != MemtrackType::OTHER && type != MemtrackType::GL && type != MemtrackType::GRAPHICS &&
        type != MemtrackType::MULTIMEDIA && type != MemtrackType::CAMERA) {
        return ndk::ScopedAStatus(AStatus_fromExceptionCode(EX_UNSUPPORTED_OPERATION));
    }
    _aidl_return->clear();

    int ret = 0;
    switch (type) {
    case MemtrackType::GL:
        ret = getGpuMem(pid, _aidl_return);
        break;
    case MemtrackType::GRAPHICS:
        // PID zero is reserved for total private GL memory.
        if (pid != 0) ret = getDmaBufMem(pid, _aidl_return);
        break;
    default:
        break;
    }
    if (ret) {
        _aidl_return->clear();
        if (ret == -ENOENT || ret == -ENODEV || ret == -ENOTTY || ret == -ENOTSUP)
            return ndk::ScopedAStatus(AStatus_fromExceptionCode(EX_UNSUPPORTED_OPERATION));
        return ndk::ScopedAStatus::fromServiceSpecificError(-ret);
    }

    return ndk::ScopedAStatus::ok();
}

ndk::ScopedAStatus Memtrack::getGpuDeviceInfo(std::vector<DeviceInfo>* _aidl_return) {
    DeviceInfo dev_info = {.id = 0, .name = "exynos"};
    FILE *fp;
    char gpu_model[32] = {0, }, dev_type[32] = {0, }, *r = 0;
    int i = 0;

    fp = fopen("/sys/kernel/gpu/gpu_model", "r");
    if (fp != NULL) {
	r = fgets(gpu_model, sizeof(gpu_model), fp);
	while (gpu_model[i]) {
		if (gpu_model[i] == '_') {
			dev_type[i] = '\0';
			break;
		}
		dev_type[i] = gpu_model[i];
		i++;
	}
	fclose(fp);
    }

    _aidl_return->clear();

    if (r && !strcmp(dev_type, "AMDGPU"))
	dev_info = {.id = 0, .name = gpu_model};

    _aidl_return->emplace_back(dev_info);
    return ndk::ScopedAStatus::ok();
}

}  // namespace memtrack
}  // namespace hardware
}  // namespace android
}  // namespace aidl
