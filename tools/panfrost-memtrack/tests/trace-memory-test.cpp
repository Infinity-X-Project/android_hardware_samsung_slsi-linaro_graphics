/* SPDX-License-Identifier: Apache-2.0 */
#include "../../../base/libmemtrack/TraceMemory.h"
#include <cassert>
#include <cstdarg>
#include <cstring>

using namespace exynos_memtrack;
static int mode, opened, closed;
extern "C" int __wrap_open(const char *path, int flags, ...) {
    assert(!strcmp(path, "/dev/dmabuf_trace"));
    assert(flags & O_CLOEXEC);
    ++opened;
    if (mode == 1) { errno = ENOENT; return -1; }
    return 37;
}
extern "C" int __wrap_close(int fd) { assert(fd == 37); ++closed; return 0; }
extern "C" int __wrap_ioctl(int fd, unsigned long request, ...) {
    assert(fd == 37 && request == kGetMemory);
    va_list ap; va_start(ap, request);
    auto *data = va_arg(ap, TraceMemory *); va_end(ap);
    assert(data->pid == 123 && data->type == 2 && data->count == 4);
    assert(data->version == 0 && data->reserved[0] == 0 && data->reserved[1] == 0);
    for (unsigned i = 0; i < 4; ++i) data->size_in_bytes[i] = 4096 * (i + 1);
    switch (mode) {
    case 2: errno = EACCES; return -1;
    case 3: ++data->count; break;
    case 4: ++data->flags[0]; break;
    case 5: data->size_in_bytes = nullptr; break;
    case 6: return 1;
    case 7: ++data->pid; break;
    case 8: ++data->type; break;
    case 9: data->flags = nullptr; break;
    }
    return 0;
}
int main() {
    uint32_t flags[4] = {1, 2, 3, 4}, values[4] = {};
    assert(queryTrace(123, 2, 4, flags, values) == 0 && values[3] == 16384);
    for (mode = 1; mode <= 9; ++mode) {
        for (auto &v : values) v = 999;
        assert(queryTrace(123, 2, 4, flags, values) < 0);
        for (auto v : values) assert(v == 999);
    }
    assert(opened == 10 && closed == 9);
    assert(queryTrace(-1, 2, 4, flags, values) == -EINVAL);
    assert(queryTrace(1, 2, 5, flags, values) == -EINVAL);
    uint64_t v = 0;
    assert(parseUnsigned("18446744073709551615", 20, 10, UINT64_MAX, &v) && v == UINT64_MAX);
    assert(!parseUnsigned("18446744073709551616", 20, 10, UINT64_MAX, &v));
    assert(!parseUnsigned("-1", 2, 10, UINT64_MAX, &v));
    assert(!parseUnsigned("0x", 2, 16, UINT32_MAX, &v));
    assert(parseUnsigned("0xFFFFFFFF", 10, 16, UINT32_MAX, &v) && v == UINT32_MAX);
    assert(!parseUnsigned("0x100000000", 11, 16, UINT32_MAX, &v));
    assert(!parseUnsigned("8", 1, 10, 7, &v));
}
