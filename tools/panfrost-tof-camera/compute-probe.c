/* SPDX-License-Identifier: Apache-2.0 */
#define CL_TARGET_OPENCL_VERSION 200
#include <CL/cl.h>
#include <dlfcn.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TOF_SYMBOL(name) static __typeof__(&name) p_##name;
#include "../panfrost-tof/required-symbols.h"
#undef TOF_SYMBOL

static int load_symbols(void *lib)
{
    int missing = 0;
#define TOF_SYMBOL(name) do { \
    p_##name = (__typeof__(p_##name))dlsym(lib, #name); \
    if (!p_##name) { fprintf(stderr, "missing: %s\n", #name); ++missing; } \
} while (0);
#include "../panfrost-tof/required-symbols.h"
#undef TOF_SYMBOL
    return missing;
}

static int probe(cl_device_id dev)
{
    static const char source[] =
        "__kernel void step(__global int *x) { x[get_global_id(0)] += 7; }";
    const char *src = source;
    const size_t global = 4;
    cl_int err = CL_SUCCESS;
    cl_context ctx = NULL;
    cl_command_queue q = NULL;
    cl_program prog = NULL;
    cl_kernel kernel = NULL;
    cl_mem buf = NULL, img = NULL;
    cl_int data[] = {1, 2, 3, 4};
    cl_bool images = CL_FALSE;
    char name[256] = {0};
    int result = 1;
#define CHECK(call) do { err = (call); if (err != CL_SUCCESS) { \
    fprintf(stderr, "%s: %d\n", #call, err); goto done; } } while (0)
#define CREATE(var, call) do { var = (call); if (err != CL_SUCCESS || !var) { \
    fprintf(stderr, "%s: %d\n", #call, err); goto done; } } while (0)
    CHECK(p_clGetDeviceInfo(dev, CL_DEVICE_NAME, sizeof(name)-1, name, NULL));
    printf("Device: %s\n", name);
    CHECK(p_clGetDeviceInfo(dev, CL_DEVICE_IMAGE_SUPPORT, sizeof(images), &images, NULL));
    printf("Image support: %s\n", images ? "yes" : "no");
    CREATE(ctx, p_clCreateContext(NULL, 1, &dev, NULL, NULL, &err));
    CREATE(q, p_clCreateCommandQueueWithProperties(ctx, dev, NULL, &err));
    CREATE(prog, p_clCreateProgramWithSource(ctx, 1, &src, NULL, &err));
    err = p_clBuildProgram(prog, 1, &dev, NULL, NULL, NULL);
    if (err != CL_SUCCESS) {
        char log[4096] = {0};
        p_clGetProgramBuildInfo(prog, dev, CL_PROGRAM_BUILD_LOG, sizeof(log)-1, log, NULL);
        fprintf(stderr, "source build: %d %s\n", err, log);
        goto done;
    }
    CREATE(kernel, p_clCreateKernel(prog, "step", &err));
    CREATE(buf, p_clCreateBuffer(ctx, CL_MEM_READ_WRITE | CL_MEM_COPY_HOST_PTR, sizeof(data), data, &err));
    CHECK(p_clSetKernelArg(kernel, 0, sizeof(buf), &buf));
    CHECK(p_clEnqueueNDRangeKernel(q, kernel, 1, NULL, &global, NULL, 0, NULL, NULL));
    CHECK(p_clEnqueueReadBuffer(q, buf, CL_TRUE, 0, sizeof(data), data, 0, NULL, NULL));
    for (size_t i = 0; i < global; ++i) {
        if (data[i] != (cl_int)i + 8) { fprintf(stderr, "incorrect compute result\n"); goto done; }
    }
    puts("PASS: source compilation and buffer compute");
    if (!images) { fprintf(stderr, "FAIL: image support required for Note10+ ToF\n"); goto done; }
    const cl_image_format format = {CL_RGBA, CL_FLOAT};
    const cl_image_desc desc = {.image_type = CL_MEM_OBJECT_IMAGE2D, .image_width = 4, .image_height = 4};
    CREATE(img, p_clCreateImage(ctx, CL_MEM_READ_WRITE, &format, &desc, NULL, &err));
    puts("PASS: RGBA float image allocation (not image-kernel validation)");
    result = 0;
done:
    if (img) p_clReleaseMemObject(img);
    if (buf) p_clReleaseMemObject(buf);
    if (kernel) p_clReleaseKernel(kernel);
    if (prog) p_clReleaseProgram(prog);
    if (q) p_clReleaseCommandQueue(q);
    if (ctx) p_clReleaseContext(ctx);
    return result;
#undef CHECK
#undef CREATE
}

int main(int argc, char **argv)
{
    if (argc != 4 || (strcmp(argv[2], "gpu") && strcmp(argv[2], "cpu"))) {
        fprintf(stderr, "usage: %s /absolute/bridge.so gpu|cpu platform-index\n", argv[0]); return 2;
    }
    char *end = NULL;
    errno = 0;
    unsigned long index = strtoul(argv[3], &end, 10);
    if (errno || !argv[3][0] || argv[3][0] < '0' || argv[3][0] > '9' || *end || index >= 256) return 2;
    cl_device_type type = !strcmp(argv[2], "gpu") ? CL_DEVICE_TYPE_GPU : CL_DEVICE_TYPE_CPU;
    if (argv[1][0] != '/') { fprintf(stderr, "absolute provider path required\n"); return 2; }
    void *lib = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
    if (!lib) { fprintf(stderr, "dlopen: %s\n", dlerror()); return 1; }
    int result = 1;
    if (load_symbols(lib)) goto done;
    puts("PASS: required OpenCL symbols resolve");
    cl_uint count = 0;
    cl_int err = p_clGetPlatformIDs(0, NULL, &count);
    if (err != CL_SUCCESS || !count || count > 256) {
        fprintf(stderr, "platform enumeration: status=%d count=%u\n", err, count); goto done;
    }
    cl_platform_id platforms[256];
    err = p_clGetPlatformIDs(count, platforms, NULL);
    if (err != CL_SUCCESS) { fprintf(stderr, "platform list: %d\n", err); goto done; }
    if (index >= count) { fprintf(stderr, "Selected platform unavailable\n"); goto done; }
    cl_device_id dev = NULL;
    cl_uint devices = 0;
    err = p_clGetDeviceIDs(platforms[index], type, 1, &dev, &devices);
    if (err != CL_SUCCESS || !dev || devices != 1) {
        fprintf(stderr, "Expected exactly one device of selected type; status=%d count=%u\n", err, devices); goto done;
    }
    cl_device_type actual = 0;
    if (p_clGetDeviceInfo(dev, CL_DEVICE_TYPE, sizeof(actual), &actual, NULL) != CL_SUCCESS || !(actual & type)) goto done;
    result = probe(dev);
    if (result) fprintf(stderr, "FAIL: selected device failed; no automatic fallback\n");
done:
    /* Process exit owns provider teardown; avoid unloading vendor driver code. */
    return result;
}
