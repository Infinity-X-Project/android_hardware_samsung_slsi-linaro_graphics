/* SPDX-License-Identifier: Apache-2.0 */
#define CL_TARGET_OPENCL_VERSION 200
#include <CL/cl.h>
#include <dlfcn.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define TOF_SYMBOL(name) static __typeof__(&name) p_##name;
#include "../panfrost-tof/required-symbols.h"
#undef TOF_SYMBOL

static int load(void *lib)
{
#define TOF_SYMBOL(name) do { p_##name = (__typeof__(p_##name))dlsym(lib, #name); \
    if (!p_##name) { fprintf(stderr, "Missing %s\n", #name); return 1; } } while (0);
#include "../panfrost-tof/required-symbols.h"
#undef TOF_SYMBOL
    return 0;
}

static int number(const char *s, unsigned long min, unsigned long max, unsigned long *out)
{
    char *end;
    if (!s[0]) return 1;
    for (const char *p = s; *p; ++p) if (*p < '0' || *p > '9') return 1;
    errno = 0;
    *out = strtoul(s, &end, 10);
    return errno || *end || *out < min || *out > max;
}

static int cycle(cl_device_id dev, size_t n, unsigned long iterations, unsigned long seq)
{
    static const char source[] = "__kernel void step(__global uint *x, uint bias) { size_t i=get_global_id(0); x[i]=x[i]*3u+bias; }";
    const char *src = source;
    const cl_queue_properties props[] = {CL_QUEUE_PROPERTIES, CL_QUEUE_PROFILING_ENABLE, 0};
    cl_context ctx = NULL;
    cl_command_queue q = NULL;
    cl_program prog = NULL;
    cl_kernel kernel = NULL;
    cl_mem a = NULL, b = NULL;
    cl_event event = NULL;
    cl_int err = CL_SUCCESS;
    int rc = 1;
    cl_ulong sum = 0, max = 0;
    cl_uint *data = malloc(n * sizeof(*data));
    if (!data) return 1;
#define CHECK(call) do { err = (call); if (err != CL_SUCCESS) { fprintf(stderr, "%s: %d\n", #call, err); goto done; } } while (0)
#define CREATE(var, call) do { err = CL_INVALID_OPERATION; var = (call); if (err != CL_SUCCESS || !var) { fprintf(stderr, "%s: %d\n", #call, err); goto done; } } while (0)
    CREATE(ctx, p_clCreateContext(NULL, 1, &dev, NULL, NULL, &err));
    CREATE(q, p_clCreateCommandQueueWithProperties(ctx, dev, props, &err));
    CREATE(prog, p_clCreateProgramWithSource(ctx, 1, &src, NULL, &err));
    err = p_clBuildProgram(prog, 1, &dev, "-cl-std=CL1.2", NULL, NULL);
    if (err != CL_SUCCESS) {
        char log[4096] = {0};
        p_clGetProgramBuildInfo(prog, dev, CL_PROGRAM_BUILD_LOG, sizeof(log)-1, log, NULL);
        fprintf(stderr, "build: %d %s\n", err, log); goto done;
    }
    CREATE(kernel, p_clCreateKernel(prog, "step", &err));
    CREATE(a, p_clCreateBuffer(ctx, CL_MEM_READ_WRITE, n*sizeof(*data), NULL, &err));
    CREATE(b, p_clCreateBuffer(ctx, CL_MEM_READ_WRITE, n*sizeof(*data), NULL, &err));
    CHECK(p_clSetKernelArg(kernel, 0, sizeof(b), &b));
    for (unsigned long j = 0; j < iterations; ++j) {
        cl_uint seed = (cl_uint)(seq * 1009UL + j), bias = (cl_uint)(j+17);
        cl_ulong start = 0, end = 0;
        CHECK(p_clEnqueueFillBuffer(q, a, &seed, sizeof(seed), 0, n*sizeof(*data), 0, NULL, NULL));
        CHECK(p_clEnqueueCopyBuffer(q, a, b, 0, 0, n*sizeof(*data), 0, NULL, NULL));
        CHECK(p_clSetKernelArg(kernel, 1, sizeof(bias), &bias));
        CHECK(p_clEnqueueNDRangeKernel(q, kernel, 1, NULL, &n, NULL, 0, NULL, &event));
        if (!event) { fputs("Missing event\n", stderr); goto done; }
        CHECK(p_clFlush(q));
        CHECK(p_clWaitForEvents(1, &event));
        CHECK(p_clGetEventProfilingInfo(event, CL_PROFILING_COMMAND_START, sizeof(start), &start, NULL));
        CHECK(p_clGetEventProfilingInfo(event, CL_PROFILING_COMMAND_END, sizeof(end), &end, NULL));
        if (end < start || UINT64_MAX - sum < end-start) { fputs("Invalid profiling interval\n", stderr); goto done; }
        sum += end-start; if (end-start > max) max = end-start;
        err = p_clReleaseEvent(event); event = NULL;
        if (err != CL_SUCCESS) { fprintf(stderr, "clReleaseEvent: %d\n", err); goto done; }
        CHECK(p_clEnqueueReadBuffer(q, b, CL_TRUE, 0, n*sizeof(*data), data, 0, NULL, NULL));
        for (size_t i = 0; i < n; ++i) if (data[i] != seed*3u+bias) {
            fprintf(stderr, "Mismatch cycle=%lu iteration=%lu index=%zu\n", seq, j, i); goto done;
        }
    }
    rc = 0;
done:
    /* No pending host-memory accesses: readback is blocking; fill copies its pattern. */
#define RELEASE(obj, fn) do { if (obj && p_##fn(obj) != CL_SUCCESS) { fprintf(stderr, "%s failed\n", #fn); rc = 1; } } while (0)
    RELEASE(event, clReleaseEvent); RELEASE(b, clReleaseMemObject); RELEASE(a, clReleaseMemObject);
    RELEASE(kernel, clReleaseKernel); RELEASE(prog, clReleaseProgram);
    RELEASE(q, clReleaseCommandQueue); RELEASE(ctx, clReleaseContext);
    free(data);
    if (!rc) printf("PASS cycle=%lu iterations=%lu kernel_mean_ns=%llu kernel_max_ns=%llu\n", seq, iterations, (unsigned long long)(sum/iterations), (unsigned long long)max);
    return rc;
#undef CHECK
#undef CREATE
#undef RELEASE
}

int main(int argc, char **argv)
{
    unsigned long index, cycles, iterations, elements;
    if (argc != 7 || argv[1][0] != '/' || (strcmp(argv[2], "gpu") && strcmp(argv[2], "cpu")) ||
        number(argv[3],0,255,&index) || number(argv[4],1,100,&cycles) ||
        number(argv[5],1,1000,&iterations) || number(argv[6],1,1048576,&elements) || cycles*iterations > 10000) {
        fprintf(stderr,"Usage: %s /absolute/bridge.so gpu|cpu platform-index cycles iterations elements\n",argv[0]); return 2;
    }
    void *lib = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
    if (!lib) { fprintf(stderr,"dlopen: %s\n",dlerror()); return 1; }
    if (load(lib)) return 1;
    cl_platform_id platforms[256]; cl_uint count = 0, devices = 0;
    cl_device_id dev = NULL;
    cl_device_type actual = 0, type = !strcmp(argv[2],"gpu") ? CL_DEVICE_TYPE_GPU : CL_DEVICE_TYPE_CPU;
    char name[256] = {0};
    if (p_clGetPlatformIDs(0,NULL,&count) != CL_SUCCESS || !count || count > 256 || index >= count ||
        p_clGetPlatformIDs(count,platforms,NULL) != CL_SUCCESS ||
        p_clGetDeviceIDs(platforms[index],type,1,&dev,&devices) != CL_SUCCESS || devices != 1 || !dev ||
        p_clGetDeviceInfo(dev,CL_DEVICE_TYPE,sizeof(actual),&actual,NULL) != CL_SUCCESS || actual != type ||
        p_clGetDeviceInfo(dev,CL_DEVICE_NAME,sizeof(name)-1,name,NULL) != CL_SUCCESS) {
        fputs("Selected device not available or ambiguous\n",stderr); return 1;
    }
    printf("Device: %s (%s)\n",name,argv[2]);
    for (unsigned long i=0;i<cycles;++i) if (cycle(dev,elements,iterations,i)) return 1;
    puts("PASS: synthetic compute stress; not ToF accuracy or production approval");
    return 0; /* Provider remains resident until process exit. */
}
