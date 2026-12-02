/* SPDX-License-Identifier: Apache-2.0 */
#define CL_TARGET_OPENCL_VERSION 300
#include <CL/cl.h>
#include <CL/cl_ext.h>
#include <assert.h>
#include <dlfcn.h>
#include <pthread.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define TOF_SYMBOL(name) static __typeof__(&name) p_##name;
#include "../panfrost-tof/required-symbols.h"
#undef TOF_SYMBOL
static int expect_ok;
static void *worker(void *unused)
{
    (void)unused;
    for (int i = 0; i < 100; i++) {
        cl_uint count = 99;
        cl_int err = p_clGetPlatformIDs(0, NULL, &count);
        assert(err == (expect_ok ? CL_SUCCESS : CL_PLATFORM_NOT_FOUND_KHR));
        assert(count == (expect_ok ? 7U : 0U));
    }
    return NULL;
}
static void CL_CALLBACK callback(cl_program program, void *data)
{
    assert(program == (cl_program)(uintptr_t)123);
    *(int *)data += 1;
}
int main(int argc, char **argv)
{
    assert(argc == 3);
    expect_ok = strcmp(argv[2], "ok") == 0;
    void *handle = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
    assert(handle);
#define TOF_SYMBOL(name) p_##name = (__typeof__(p_##name))dlsym(handle, #name); assert(p_##name);
#include "../panfrost-tof/required-symbols.h"
#undef TOF_SYMBOL
    pthread_t threads[16];
    for (size_t i = 0; i < 16; i++) assert(!pthread_create(&threads[i], NULL, worker, NULL));
    for (size_t i = 0; i < 16; i++) assert(!pthread_join(threads[i], NULL));
    cl_int err = 999;
    cl_mem mem = p_clCreateBuffer(NULL, 0, 1234, NULL, &err);
    assert(mem == (expect_ok ? (cl_mem)(uintptr_t)1234 : NULL));
    assert(err == (expect_ok ? CL_INVALID_BUFFER_SIZE : CL_INVALID_OPERATION));
    cl_int binary_status = 999;
    assert(!p_clCreateProgramWithBinary(NULL, 0, NULL, NULL, NULL, &binary_status, &err));
    assert(err == (expect_ok ? CL_INVALID_BINARY : CL_INVALID_OPERATION));
    assert(binary_status == (expect_ok ? CL_INVALID_BINARY : 999));
    int calls = 0;
    err = p_clBuildProgram((cl_program)(uintptr_t)123, 0, NULL, NULL, callback, &calls);
    assert(err == (expect_ok ? CL_BUILD_PROGRAM_FAILURE : CL_INVALID_OPERATION));
    assert(calls == expect_ok);
    assert(p_clReleaseMemObject(NULL) == (expect_ok ? CL_INVALID_VALUE : CL_INVALID_OPERATION));
    return 0;
}
