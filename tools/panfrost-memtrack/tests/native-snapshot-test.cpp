/* SPDX-License-Identifier: Apache-2.0 */
#include <cassert>
#include <cstdarg>
#include <cstdio>
#include "../../../base/libmemtrack/PanfrostSnapshot.h"
using namespace exynos_memtrack;

static int mode;
static int calls;
extern "C" int __wrap_ioctl(int fd, unsigned long cmd, ...) {
    assert(fd == 42);
    va_list ap;
    va_start(ap, cmd);
    if (cmd == kDrmVersionIoctl) {
        auto* v = va_arg(ap, NativeDrmVersion*);
        va_end(ap);
        ++calls;
        if (mode == 1) { errno = EACCES; return -1; }
        const char* driver = mode == 2 ? "othergpu" : "panfrost";
        memcpy(v->name, driver, strlen(driver));
        v->nameLen = strlen(driver);
        return 0;
    }
    assert(cmd == kNativeSnapshotIoctl && calls == 1);
    ++calls;
    auto* s = va_arg(ap, PanfrostNativeSnapshot*);
    va_end(ap);
    assert(s->version == 1 && s->size == 40 && s->scope == 1 &&
           !s->pid && !s->count && !s->flags && !s->bytes && !s->reserved);
    if (mode == 3) { errno = EAGAIN; return -1; }
    if (mode == 4) { errno = EOPNOTSUPP; return -1; }
    if (mode == 5) { errno = E2BIG; return -1; }
    const uint64_t page = sysconf(_SC_PAGESIZE);
    s->flags = 1;
    s->count = 2;
    s->bytes = page * 3;
    switch (mode) {
    case 6: s->flags = 0; break;
    case 7: s->count = 17; break;
    case 8: s->version = 2; break;
    case 9: s->reserved = 1; break;
    case 10: s->bytes += 1; break;
    case 11: s->bytes = page; break;
    case 12: s->count = 0; break;
    case 13: s->pid = 3; break;
    case 14: s->size = 8; break;
    case 15: s->scope = 2; break;
    case 16: return 1;
    case 17: s->count = 0; s->bytes = 0; break;
    }
    return 0;
}
int main() {
    const int expected[] = {0, -EACCES, -ENODEV, -EAGAIN, -EOPNOTSUPP, -E2BIG,
                            -EIO, -EIO, -EIO, -EIO, -EIO, -EIO, -EIO, -EIO,
                            -EIO, -EIO, -EIO, 0};
    for (mode = 0; mode < 18; ++mode) {
        calls = 0;
        uint64_t bytes = 99;
        uint32_t count = 99;
        assert(queryPanfrostNativeSnapshot(42, UINT64_MAX, &bytes, &count) == expected[mode]);
        if (expected[mode]) assert(bytes == 99 && count == 99);
        else if (mode == 17) assert(bytes == 0 && count == 0);
        else assert(bytes == static_cast<uint64_t>(sysconf(_SC_PAGESIZE)) * 3 && count == 2);
        assert(calls == ((mode == 1 || mode == 2) ? 1 : 2));
    }
    mode = calls = 0;
    uint64_t bytes = 99; uint32_t count = 99;
    assert(queryPanfrostNativeSnapshot(42, 1, &bytes, &count) == -EOVERFLOW);
    assert(bytes == 99 && count == 99);
    assert(queryPanfrostNativeSnapshot(-1, UINT64_MAX, &bytes, &count) == -EINVAL);
    assert(queryPanfrostNativeSnapshot(42, UINT64_MAX, nullptr, &count) == -EINVAL);
    puts("Native snapshot client validation passed");
}
