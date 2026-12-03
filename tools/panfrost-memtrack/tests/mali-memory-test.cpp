/* SPDX-License-Identifier: Apache-2.0 */
#include "../../../base/libmemtrack/MaliMemory.h"
#include <cassert>

static void check(const char* text, int want, uint64_t bytes = 0) {
    FILE* fp = tmpfile();
    assert(fp);
    assert(fputs(text, fp) >= 0);
    rewind(fp);
    uint64_t out = 123;
    assert(exynos_memtrack::readMaliMemory(fp, &out) == want);
    assert(out == (want ? 123 : bytes));
    fclose(fp);
}

int main() {
    check("Channel: Native Buffer (Total memory: 4096)\nTotal allocated memory: 8192\n", 0, 4096);
    check("Total allocated memory: 8192\n", 0, 8192);
    check("Total allocated memory: 0\n", 0, 0);
    check("Total allocated memory: 18446744073709551615\n", 0, UINT64_MAX);
    check("Total allocated memory: 18446744073709551616\n", -EIO);
    check("Total allocated memory: -1\n", -EIO);
    check("Total allocated memory: 1\nTotal allocated memory: 1\n", -EIO);
    check("Channel: Native Buffer (Total memory: 5)\nTotal allocated memory: 4\n", -EIO);
    check("Channel: Native Buffer (Total memory: 5\nTotal allocated memory: 9\n", -EIO);
    check("Total allocated memory: 1", -EIO);
    check("unrecognized\n", -EIO);
    puts("legacy Mali profile validation: PASS");
}
