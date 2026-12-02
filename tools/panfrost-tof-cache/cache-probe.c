/* SPDX-License-Identifier: Apache-2.0 */
/* Isolated source/cache compatibility test. Never writes a vendor cache. */
#define CL_TARGET_OPENCL_VERSION 300
#include <CL/cl.h>
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TOF_SYMBOL(name) static __typeof__(&name) p_##name;
#include "../panfrost-tof/required-symbols.h"
#undef TOF_SYMBOL

static int load(void *lib)
{
#define TOF_SYMBOL(name) do { \
    p_##name = (__typeof__(p_##name))dlsym(lib, #name); \
    if (!p_##name) { fprintf(stderr, "missing: %s\n", #name); return 1; } \
} while (0);
#include "../panfrost-tof/required-symbols.h"
#undef TOF_SYMBOL
    return 0;
}

static char *read_source(const char *path, size_t *len)
{
    FILE *f = fopen(path, "rb");
    char *s = NULL;
    if (!f) return NULL;
    if (fseek(f, 0, SEEK_END)) goto done;
    long size = ftell(f);
    if (size <= 0 || size > 1024 * 1024 || fseek(f, 0, SEEK_SET)) goto done;
    s = malloc((size_t)size + 1);
    if (!s) goto done;
    if (fread(s, 1, (size_t)size, f) != (size_t)size || memchr(s, 0, (size_t)size)) {
        free(s); s = NULL; goto done;
    }
    s[size] = 0;
    *len = (size_t)size;
done:
    fclose(f);
    return s;
}

static int build(cl_program p, cl_device_id dev, const char *options)
{
    cl_int e = p_clBuildProgram(p, 1, &dev, options, NULL, NULL);
    if (e == CL_SUCCESS) return 0;
    fprintf(stderr, "build failed: %d\n", e);
    size_t n = 0;
    if (p_clGetProgramBuildInfo(p, dev, CL_PROGRAM_BUILD_LOG, 0, NULL, &n) == CL_SUCCESS
        && n && n <= 1024 * 1024) {
        char *log = calloc(n + 1, 1);
        if (log) {
            if (p_clGetProgramBuildInfo(p, dev, CL_PROGRAM_BUILD_LOG, n, log, NULL) == CL_SUCCESS)
                fprintf(stderr, "%s\n", log);
            free(log);
        }
    }
    return 1;
}

static int kernels(cl_program p, int count, char **names)
{
    for (int i = 0; i < count; ++i) {
        cl_int e = CL_SUCCESS;
        cl_kernel k = p_clCreateKernel(p, names[i], &e);
        if (k && p_clReleaseKernel(k) != CL_SUCCESS) return 1;
        if (!k || e != CL_SUCCESS) {
            fprintf(stderr, "kernel %s: %d\n", names[i], e); return 1;
        }
    }
    return 0;
}

static int test(cl_device_id dev, const char *src, size_t len,
                const char *options, int count, char **names)
{
    static const unsigned char invalid[] = "invalid-tof-cache-v1";
    const unsigned char *bytes = invalid;
    size_t size = sizeof(invalid);
    cl_int e = CL_SUCCESS, status = CL_SUCCESS;
    cl_context ctx = NULL;
    cl_program bad = NULL, source = NULL, cached = NULL;
    unsigned char *binary = NULL;
    cl_uint devices = 0;
    int rc = 1;
    char name[256] = {0};
    if (p_clGetDeviceInfo(dev, CL_DEVICE_NAME, sizeof(name)-1, name, NULL) != CL_SUCCESS) goto done;
    printf("Device: %s\n", name);
    ctx = p_clCreateContext(NULL, 1, &dev, NULL, NULL, &e);
    if (!ctx || e != CL_SUCCESS) goto done;
    /* Match vendor call: binary_status=NULL. A rejected cache is not success. */
    bad = p_clCreateProgramWithBinary(ctx, 1, &dev, &size, &bytes, NULL, &e);
    if (bad || e != CL_INVALID_BINARY) {
        fprintf(stderr, "expected CL_INVALID_BINARY, got %d (handle %s)\n", e, bad ? "non-null" : "null"); goto done;
    }
    puts("PASS: invalid binary rejected");
    /* The caller owns the matching source, not the forwarding ABI. */
    source = p_clCreateProgramWithSource(ctx, 1, &src, &len, &e);
    if (!source || e != CL_SUCCESS || build(source, dev, options) || kernels(source, count, names)) goto done;
    puts("PASS: source build and kernel creation");
    if (p_clGetProgramInfo(source, CL_PROGRAM_NUM_DEVICES, sizeof(devices), &devices, NULL) != CL_SUCCESS || devices != 1) goto done;
    size = 0;
    if (p_clGetProgramInfo(source, CL_PROGRAM_BINARY_SIZES, sizeof(size), &size, NULL) != CL_SUCCESS || !size || size > 64 * 1024 * 1024) goto done;
    binary = malloc(size);
    if (!binary) goto done;
    if (p_clGetProgramInfo(source, CL_PROGRAM_BINARIES, sizeof(binary), &binary, NULL) != CL_SUCCESS) goto done;
    bytes = binary;
    cached = p_clCreateProgramWithBinary(ctx, 1, &dev, &size, &bytes, &status, &e);
    if (!cached || e != CL_SUCCESS || status != CL_SUCCESS || build(cached, dev, options) || kernels(cached, count, names)) goto done;
    puts("PASS: provider-native binary round trip");
    rc = 0;
done:
    if (cached && p_clReleaseProgram(cached) != CL_SUCCESS) rc = 1;
    if (source && p_clReleaseProgram(source) != CL_SUCCESS) rc = 1;
    if (bad && p_clReleaseProgram(bad) != CL_SUCCESS) rc = 1;
    if (ctx && p_clReleaseContext(ctx) != CL_SUCCESS) rc = 1;
    free(binary);
    if (rc) fprintf(stderr, "FAIL: source/cache compatibility, last create status %d\n", e);
    return rc;
}

int main(int argc, char **argv)
{
    if (argc < 7 || argv[1][0] != '/' || (strcmp(argv[2], "gpu") && strcmp(argv[2], "cpu"))) {
        fprintf(stderr, "usage: %s /absolute/bridge.so gpu|cpu PLATFORM_INDEX SOURCE.cl BUILD_OPTIONS KERNEL [KERNEL...]\n", argv[0]); return 2;
    }
    char *end = NULL;
    unsigned long index = strtoul(argv[3], &end, 10);
    if (!argv[3][0] || *end || index >= 256) return 2;
    size_t len = 0;
    char *source = read_source(argv[4], &len);
    if (!source) { fprintf(stderr, "invalid source file\n"); return 1; }
    void *lib = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
    int rc = 1;
    if (!lib) { fprintf(stderr, "dlopen: %s\n", dlerror()); goto done; }
    if (load(lib)) goto done;
    cl_uint n = 0;
    cl_platform_id platforms[256];
    if (p_clGetPlatformIDs(0, NULL, &n) != CL_SUCCESS || !n || n > 256 || index >= n ||
        p_clGetPlatformIDs(n, platforms, NULL) != CL_SUCCESS) {
        fprintf(stderr, "selected platform unavailable\n"); goto done;
    }
    cl_device_id dev = NULL;
    cl_device_type type = strcmp(argv[2], "gpu") == 0 ? CL_DEVICE_TYPE_GPU : CL_DEVICE_TYPE_CPU;
    if (p_clGetDeviceIDs(platforms[index], type, 1, &dev, NULL) != CL_SUCCESS || !dev) {
        fprintf(stderr, "selected device unavailable\n"); goto done;
    }
    rc = test(dev, source, len, argv[5][0] ? argv[5] : NULL, argc - 6, argv + 6);
done:
    free(source);
    /* Provider stays loaded until process exit. */
    return rc;
}
