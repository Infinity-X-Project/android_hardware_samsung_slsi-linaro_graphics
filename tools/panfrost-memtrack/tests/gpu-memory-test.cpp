/* SPDX-License-Identifier: Apache-2.0 */
#include <cassert>
#include <cstdio>
#include <string>
#include "../../../base/libmemtrack/GpuMemory.h"

static void test(const std::string& text, int pid, uint64_t max,
                 int expected, uint64_t value = 0) {
    FILE* fp = tmpfile();
    assert(fp);
    assert(fwrite(text.data(), 1, text.size(), fp) == text.size());
    rewind(fp);
    uint64_t out = UINT64_MAX;
    assert(exynos_memtrack::readGpuMemory(fp, pid, max, &out) == expected);
    assert(out == (expected ? UINT64_MAX : value));
    assert(!fclose(fp));
}
int main() {
    test("header\npid: 1 4096\npid: 2 8192\n", 1, UINT64_MAX, 0, 4096);
    test("pid: 1 4096\n", 2, UINT64_MAX, 0, 0);
    test("pid: 0 8192\n", 0, UINT64_MAX, 0, 8192);
    test("pid: 1 4096\n", 0, UINT64_MAX, -ENOTSUP);
    test("header\n", 1, UINT64_MAX, -ENOTSUP);
    test("", 1, UINT64_MAX, -ENOTSUP);
    test("pid: 1 4294967296\n", 1, UINT32_MAX, -EOVERFLOW);
    test("pid: 2 4294967296\npid: 1 7\n", 1, UINT32_MAX, 0, 7);
    test("pid: 1 18446744073709551616\n", 1, UINT64_MAX, -EIO);
    test("pid: 1 -1\n", 1, UINT64_MAX, -EIO);
    test("pid: 1 3\npid: 1 3\n", 1, UINT64_MAX, -EIO);
    test("pid: 2 3\npid: 2 4\npid: 1 5\n", 1, UINT64_MAX, -EIO);
    test("pid: 1 3\npid: 2 x\n", 1, UINT64_MAX, -EIO);
    test("pid: 1 3 extra\n", 1, UINT64_MAX, -EIO);
    test("pid: 1 3", 1, UINT64_MAX, -EIO);
    test(std::string(1024, 'x') + "\n", 1, UINT64_MAX, -EIO);
    test("pid: 1 3\n", -1, UINT64_MAX, -EINVAL);
}
