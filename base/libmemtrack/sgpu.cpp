#include <errno.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <log/log.h>

#include <hardware/memtrack.h>

#include "memtrack_exynos.h"
#include "GpuMemory.h"

/* Following includes added for directory parsing. */
#include <sys/types.h>
#include <dirent.h>

/* Some general defines. */
#define ARRAY_SIZE(x) (sizeof(x)/sizeof(x[0]))
#define min(x, y) ((x) < (y) ? (x) : (y))

struct memtrack_record sgpu_record_templates[] = {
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

int sgpu_memtrack_get_memory(pid_t pid, int __unused type,
                             struct memtrack_record *records,
                             size_t *num_records)
{
    if (!num_records || pid < 0 || (*num_records && !records)) return -EINVAL;
    const size_t allocated_records = min(*num_records, ARRAY_SIZE(sgpu_record_templates));
    *num_records = ARRAY_SIZE(sgpu_record_templates);
    // Keep the legacy two-call record count contract.
    if (!allocated_records) return 0;

    uint64_t bytes = 0;
    int ret = exynos_memtrack::queryGpuMemory(pid, SIZE_MAX, &bytes);
    if (ret) return ret;
    memcpy(records, sgpu_record_templates,
           sizeof(struct memtrack_record) * allocated_records);
    records[0].size_in_bytes = 0;
    if (allocated_records > 1) records[1].size_in_bytes = static_cast<size_t>(bytes);
    return 0;
}
