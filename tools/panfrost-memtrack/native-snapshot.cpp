/* SPDX-License-Identifier: Apache-2.0 */
#include <cstdio>
#include <cstring>
#include <cinttypes>
#include <fcntl.h>
#include <sys/stat.h>
#include "../../base/libmemtrack/PanfrostSnapshot.h"

int main(int argc, char** argv) {
    if (argc != 2) {
        fprintf(stderr, "Usage: %s /dev/dri/renderDxxx\n", argv[0]);
        return 2;
    }
    const int fd = open(argv[1], O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK);
    if (fd < 0) { perror("open"); return 1; }
    struct stat st = {};
    if (fstat(fd, &st) || !S_ISCHR(st.st_mode)) {
        fprintf(stderr, "Not a character device\n"); close(fd); return 1;
    }
    uint64_t bytes = 0;
    uint32_t count = 0;
    const int ret = exynos_memtrack::queryPanfrostNativeSnapshot(fd, UINT64_MAX,
                                                               &bytes, &count);
    close(fd);
    if (ret) {
        fprintf(stderr, "NATIVE_SNAPSHOT_UNAVAILABLE: %s (%d)\n", strerror(-ret), ret);
        return 1;
    }
    printf("NATIVE_DEVICE_BACKING_ONLY objects=%" PRIu32 " resident_bytes=%" PRIu64 "\n",
           count, bytes);
    return 0;
}
