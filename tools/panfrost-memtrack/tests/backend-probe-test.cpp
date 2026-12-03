/* SPDX-License-Identifier: Apache-2.0 */
#include "../../../base/libmemtrack/BackendProbe.h"
#include <cassert>
#include <cstring>

static int mode;
extern "C" int __wrap_stat(const char* path, struct stat* st) {
    assert(!strcmp(path, "/test"));
    if (mode == 0 || mode == 1) {
        st->st_mode = mode == 0 ? S_IFDIR : S_IFREG;
        return 0;
    }
    errno = mode;
    return -1;
}
int main() {
    using exynos_memtrack::probeDirectory;
    assert(probeDirectory("/test") == 1);
    mode = 1; assert(probeDirectory("/test") == -ENOTDIR);
    mode = ENOENT; assert(probeDirectory("/test") == 0);
    mode = EACCES; assert(probeDirectory("/test") == -EACCES);
    mode = EIO; assert(probeDirectory("/test") == -EIO);
    mode = ENOTDIR; assert(probeDirectory("/test") == -ENOTDIR);
}
