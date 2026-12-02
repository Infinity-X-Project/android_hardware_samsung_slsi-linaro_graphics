/* SPDX-License-Identifier: Apache-2.0 */
/* Host fixture only: exercise cache probe control flow; no compute. */
#define OMIT_clGetPlatformIDs
#define OMIT_clGetDeviceIDs
#define OMIT_clGetDeviceInfo
#define OMIT_clCreateContext
#define OMIT_clCreateProgramWithBinary
#define OMIT_clCreateProgramWithSource
#define OMIT_clBuildProgram
#define OMIT_clCreateKernel
#define OMIT_clGetProgramInfo
#define OMIT_clReleaseProgram
#define OMIT_clReleaseKernel
#define OMIT_clReleaseContext
#include "../panfrost-mali-compat/test-provider.c"
#include <string.h>
#include <stdlib.h>
#define HANDLE(type, n) ((type)(uintptr_t)(n))
static const unsigned char valid[] = {1, 3, 5, 7};
cl_int clGetPlatformIDs(cl_uint n, cl_platform_id *p, cl_uint *count) {
    if (count) *count = 1;
    if (n && p) *p = HANDLE(cl_platform_id, 1);
    return CL_SUCCESS;
}
cl_int clGetDeviceIDs(cl_platform_id p, cl_device_type t, cl_uint n, cl_device_id *d, cl_uint *count) {
    (void)p; (void)t;
    if (count) *count = 1;
    if (n && d) *d = HANDLE(cl_device_id, 2);
    return CL_SUCCESS;
}
cl_int clGetDeviceInfo(cl_device_id d, cl_device_info p, size_t n, void *v, size_t *ret) {
    (void)d; (void)p;
    const char s[] = "synthetic device";
    if (ret) *ret = sizeof(s);
    if (v && n >= sizeof(s)) memcpy(v, s, sizeof(s));
    return CL_SUCCESS;
}
cl_context clCreateContext(const cl_context_properties *p, cl_uint n, const cl_device_id *d,
    void (CL_CALLBACK *cb)(const char *, const void *, size_t, void *), void *u, cl_int *e) {
    (void)p; (void)n; (void)d; (void)cb; (void)u;
    if (e) *e = CL_SUCCESS;
    return HANDLE(cl_context, 3);
}
cl_program clCreateProgramWithBinary(cl_context c, cl_uint n, const cl_device_id *d, const size_t *l,
    const unsigned char **b, cl_int *status, cl_int *e) {
    (void)c; (void)n; (void)d;
    int ok = *l == sizeof(valid) && !memcmp(*b, valid, sizeof(valid));
    if (!ok && getenv("TOF_TEST_ACCEPT_INVALID")) ok = 1;
    if (status) *status = ok ? CL_SUCCESS : CL_INVALID_BINARY;
    if (e) *e = ok ? CL_SUCCESS : CL_INVALID_BINARY;
    return ok ? HANDLE(cl_program, 5) : NULL;
}
cl_program clCreateProgramWithSource(cl_context c, cl_uint n, const char **s, const size_t *l, cl_int *e) {
    (void)c; (void)n; (void)s; (void)l;
    if (e) *e = CL_SUCCESS;
    return HANDLE(cl_program, 4);
}
cl_int clBuildProgram(cl_program p, cl_uint n, const cl_device_id *d, const char *o,
    void (CL_CALLBACK *cb)(cl_program, void *), void *u) {
    (void)p; (void)n; (void)d; (void)o; (void)cb; (void)u;
    return getenv("TOF_TEST_BUILD_FAILURE") ? CL_BUILD_PROGRAM_FAILURE : CL_SUCCESS;
}
cl_kernel clCreateKernel(cl_program p, const char *n, cl_int *e) {
    (void)p; (void)n;
    if (e) *e = CL_SUCCESS;
    return HANDLE(cl_kernel, 6);
}
cl_int clGetProgramInfo(cl_program p, cl_program_info k, size_t n, void *v, size_t *ret) {
    (void)p; (void)ret;
    if (k == CL_PROGRAM_NUM_DEVICES && n == sizeof(cl_uint)) *(cl_uint *)v = 1;
    else if (k == CL_PROGRAM_BINARY_SIZES && n == sizeof(size_t)) *(size_t *)v = sizeof(valid);
    else if (k == CL_PROGRAM_BINARIES && n == sizeof(unsigned char *)) memcpy(*(unsigned char **)v, valid, sizeof(valid));
    else return CL_INVALID_VALUE;
    return CL_SUCCESS;
}
cl_int clReleaseProgram(cl_program p) { (void)p; return CL_SUCCESS; }
cl_int clReleaseKernel(cl_kernel k) { (void)k; return CL_SUCCESS; }
cl_int clReleaseContext(cl_context c) { (void)c; return CL_SUCCESS; }
