/* SPDX-License-Identifier: Apache-2.0 */
/* OpenCL ABI adapter for the proprietary ToF camera datapath.
 * The installed compatibility name is libGLES_mali.so, but this is not an EGL
 * or GLES implementation. OpenCL calls are forwarded to the explicit loader.
 */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#define CL_TARGET_OPENCL_VERSION 300
#include <CL/cl.h>
#include <CL/cl_ext.h>
#include <dlfcn.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

#ifndef TOF_LOADER_PATH
#error "Set TOF_LOADER_PATH to the absolute path of the isolated ICD loader"
#endif

static pthread_once_t once = PTHREAD_ONCE_INIT;
static bool ready;
static _Thread_local bool initializing;
#define TOF_SYMBOL(name) static __typeof__(&name) p_##name;
#include "../panfrost-tof/required-symbols.h"
#undef TOF_SYMBOL

#ifdef TOF_RUNTIME_DIR
/*
 * The packaged runtime lives in a private directory that is not on the
 * linker search path. Load the provider's dependencies by absolute path,
 * in dependency order, so its DT_NEEDED entries resolve to these already
 * loaded objects by SONAME. Kept resident for the life of the process.
 */
static const char *const runtime_deps[] = {
    TOF_RUNTIME_DIR "/libc++_shared.so",
    TOF_RUNTIME_DIR "/libLLVM.so",
    TOF_RUNTIME_DIR "/libLLVMSPIRVLib.so",
    TOF_RUNTIME_DIR "/libclang-cpp.so",
    TOF_RUNTIME_DIR "/libdrm.so",
};

static bool preload_runtime(void)
{
    for (size_t i = 0; i < sizeof(runtime_deps) / sizeof(runtime_deps[0]); ++i) {
        if (!dlopen(runtime_deps[i], RTLD_NOW | RTLD_LOCAL))
            return false;
    }
    return true;
}
#else
static bool preload_runtime(void)
{
    return true;
}
#endif

static void initialize(void)
{
    Dl_info self, owner;
    char *expected = NULL;
    void *handle = NULL;
    initializing = true;
    if (TOF_LOADER_PATH[0] != '/')
        goto done;
    if (!preload_runtime())
        goto done;
    expected = realpath(TOF_LOADER_PATH, NULL);
    if (!expected || !dladdr((void *)&initialize, &self))
        goto done;
    handle = dlopen(TOF_LOADER_PATH, RTLD_NOW | RTLD_LOCAL);
    if (!handle)
        goto done;
    /* All entrypoints must be defined by the explicit loader, never this shim,
     * a transitive dependency, or a globally loaded proprietary provider. */
#define TOF_SYMBOL(name) do { \
        void *sym = dlsym(handle, #name); \
        if (!sym || !dladdr(sym, &owner) || !owner.dli_fname || \
            owner.dli_fbase == self.dli_fbase) goto done; \
        char *actual = realpath(owner.dli_fname, NULL); \
        bool matches = actual && strcmp(actual, expected) == 0; \
        free(actual); \
        if (!matches) goto done; \
        p_##name = (__typeof__(p_##name))sym; \
    } while (0);
#include "../panfrost-tof/required-symbols.h"
#undef TOF_SYMBOL
    ready = true;
done:
    free(expected);
    /* Keep a successfully opened library resident, including on ABI failure.
     * Avoid running provider teardown while other code may hold its objects. */
    initializing = false;
}

static bool available(void)
{
    return !initializing && pthread_once(&once, initialize) == 0 && ready;
}

CL_API_ENTRY cl_int CL_API_CALL clBuildProgram(
    cl_program program,
    cl_uint num_devices,
    const cl_device_id * device_list,
    const char * options,
    void (CL_CALLBACK * pfn_notify)(cl_program program, void * user_data),
    void * user_data)
{
    if (!available()) {
        return CL_INVALID_OPERATION;
    }
    return p_clBuildProgram(program, num_devices, device_list, options, pfn_notify, user_data);
}

CL_API_ENTRY cl_mem CL_API_CALL clCreateBuffer(
    cl_context context,
    cl_mem_flags flags,
    size_t size,
    void * host_ptr,
    cl_int * errcode_ret)
{
    if (!available()) {
        if (errcode_ret) *errcode_ret = CL_INVALID_OPERATION;
        return NULL;
    }
    return p_clCreateBuffer(context, flags, size, host_ptr, errcode_ret);
}

CL_API_ENTRY cl_command_queue CL_API_CALL clCreateCommandQueueWithProperties(
    cl_context context,
    cl_device_id device,
    const cl_queue_properties * properties,
    cl_int * errcode_ret)
{
    if (!available()) {
        if (errcode_ret) *errcode_ret = CL_INVALID_OPERATION;
        return NULL;
    }
    return p_clCreateCommandQueueWithProperties(context, device, properties, errcode_ret);
}

CL_API_ENTRY cl_context CL_API_CALL clCreateContext(
    const cl_context_properties * properties,
    cl_uint num_devices,
    const cl_device_id * devices,
    void (CL_CALLBACK * pfn_notify)(const char * errinfo, const void * private_info, size_t cb, void * user_data),
    void * user_data,
    cl_int * errcode_ret)
{
    if (!available()) {
        if (errcode_ret) *errcode_ret = CL_INVALID_OPERATION;
        return NULL;
    }
    return p_clCreateContext(properties, num_devices, devices, pfn_notify, user_data, errcode_ret);
}

CL_API_ENTRY cl_context CL_API_CALL clCreateContextFromType(
    const cl_context_properties * properties,
    cl_device_type device_type,
    void (CL_CALLBACK * pfn_notify)(const char * errinfo, const void * private_info, size_t cb, void * user_data),
    void * user_data,
    cl_int * errcode_ret)
{
    if (!available()) {
        if (errcode_ret) *errcode_ret = CL_INVALID_OPERATION;
        return NULL;
    }
    return p_clCreateContextFromType(properties, device_type, pfn_notify, user_data, errcode_ret);
}

CL_API_ENTRY cl_mem CL_API_CALL clCreateImage(
    cl_context context,
    cl_mem_flags flags,
    const cl_image_format * image_format,
    const cl_image_desc * image_desc,
    void * host_ptr,
    cl_int * errcode_ret)
{
    if (!available()) {
        if (errcode_ret) *errcode_ret = CL_INVALID_OPERATION;
        return NULL;
    }
    return p_clCreateImage(context, flags, image_format, image_desc, host_ptr, errcode_ret);
}

CL_API_ENTRY cl_kernel CL_API_CALL clCreateKernel(
    cl_program program,
    const char * kernel_name,
    cl_int * errcode_ret)
{
    if (!available()) {
        if (errcode_ret) *errcode_ret = CL_INVALID_OPERATION;
        return NULL;
    }
    return p_clCreateKernel(program, kernel_name, errcode_ret);
}

CL_API_ENTRY cl_program CL_API_CALL clCreateProgramWithBinary(
    cl_context context,
    cl_uint num_devices,
    const cl_device_id * device_list,
    const size_t * lengths,
    const unsigned char ** binaries,
    cl_int * binary_status,
    cl_int * errcode_ret)
{
    if (!available()) {
        if (errcode_ret) *errcode_ret = CL_INVALID_OPERATION;
        return NULL;
    }
    return p_clCreateProgramWithBinary(context, num_devices, device_list, lengths, binaries, binary_status, errcode_ret);
}

CL_API_ENTRY cl_program CL_API_CALL clCreateProgramWithSource(
    cl_context context,
    cl_uint count,
    const char ** strings,
    const size_t * lengths,
    cl_int * errcode_ret)
{
    if (!available()) {
        if (errcode_ret) *errcode_ret = CL_INVALID_OPERATION;
        return NULL;
    }
    return p_clCreateProgramWithSource(context, count, strings, lengths, errcode_ret);
}

CL_API_ENTRY cl_int CL_API_CALL clEnqueueCopyBuffer(
    cl_command_queue command_queue,
    cl_mem src_buffer,
    cl_mem dst_buffer,
    size_t src_offset,
    size_t dst_offset,
    size_t size,
    cl_uint num_events_in_wait_list,
    const cl_event * event_wait_list,
    cl_event * event)
{
    if (!available()) {
        return CL_INVALID_OPERATION;
    }
    return p_clEnqueueCopyBuffer(command_queue, src_buffer, dst_buffer, src_offset, dst_offset, size, num_events_in_wait_list, event_wait_list, event);
}

CL_API_ENTRY cl_int CL_API_CALL clEnqueueFillBuffer(
    cl_command_queue command_queue,
    cl_mem buffer,
    const void * pattern,
    size_t pattern_size,
    size_t offset,
    size_t size,
    cl_uint num_events_in_wait_list,
    const cl_event * event_wait_list,
    cl_event * event)
{
    if (!available()) {
        return CL_INVALID_OPERATION;
    }
    return p_clEnqueueFillBuffer(command_queue, buffer, pattern, pattern_size, offset, size, num_events_in_wait_list, event_wait_list, event);
}

CL_API_ENTRY cl_int CL_API_CALL clEnqueueNDRangeKernel(
    cl_command_queue command_queue,
    cl_kernel kernel,
    cl_uint work_dim,
    const size_t * global_work_offset,
    const size_t * global_work_size,
    const size_t * local_work_size,
    cl_uint num_events_in_wait_list,
    const cl_event * event_wait_list,
    cl_event * event)
{
    if (!available()) {
        return CL_INVALID_OPERATION;
    }
    return p_clEnqueueNDRangeKernel(command_queue, kernel, work_dim, global_work_offset, global_work_size, local_work_size, num_events_in_wait_list, event_wait_list, event);
}

CL_API_ENTRY cl_int CL_API_CALL clEnqueueReadBuffer(
    cl_command_queue command_queue,
    cl_mem buffer,
    cl_bool blocking_read,
    size_t offset,
    size_t size,
    void * ptr,
    cl_uint num_events_in_wait_list,
    const cl_event * event_wait_list,
    cl_event * event)
{
    if (!available()) {
        return CL_INVALID_OPERATION;
    }
    return p_clEnqueueReadBuffer(command_queue, buffer, blocking_read, offset, size, ptr, num_events_in_wait_list, event_wait_list, event);
}

CL_API_ENTRY cl_int CL_API_CALL clEnqueueWriteBuffer(
    cl_command_queue command_queue,
    cl_mem buffer,
    cl_bool blocking_write,
    size_t offset,
    size_t size,
    const void * ptr,
    cl_uint num_events_in_wait_list,
    const cl_event * event_wait_list,
    cl_event * event)
{
    if (!available()) {
        return CL_INVALID_OPERATION;
    }
    return p_clEnqueueWriteBuffer(command_queue, buffer, blocking_write, offset, size, ptr, num_events_in_wait_list, event_wait_list, event);
}

CL_API_ENTRY cl_int CL_API_CALL clFlush(
    cl_command_queue command_queue)
{
    if (!available()) {
        return CL_INVALID_OPERATION;
    }
    return p_clFlush(command_queue);
}

CL_API_ENTRY cl_int CL_API_CALL clGetContextInfo(
    cl_context context,
    cl_context_info param_name,
    size_t param_value_size,
    void * param_value,
    size_t * param_value_size_ret)
{
    if (!available()) {
        return CL_INVALID_OPERATION;
    }
    return p_clGetContextInfo(context, param_name, param_value_size, param_value, param_value_size_ret);
}

CL_API_ENTRY cl_int CL_API_CALL clGetDeviceIDs(
    cl_platform_id platform,
    cl_device_type device_type,
    cl_uint num_entries,
    cl_device_id * devices,
    cl_uint * num_devices)
{
    if (!available()) {
        return CL_INVALID_OPERATION;
    }
    return p_clGetDeviceIDs(platform, device_type, num_entries, devices, num_devices);
}

CL_API_ENTRY cl_int CL_API_CALL clGetDeviceInfo(
    cl_device_id device,
    cl_device_info param_name,
    size_t param_value_size,
    void * param_value,
    size_t * param_value_size_ret)
{
    if (!available()) {
        return CL_INVALID_OPERATION;
    }
    return p_clGetDeviceInfo(device, param_name, param_value_size, param_value, param_value_size_ret);
}

CL_API_ENTRY cl_int CL_API_CALL clGetEventProfilingInfo(
    cl_event event,
    cl_profiling_info param_name,
    size_t param_value_size,
    void * param_value,
    size_t * param_value_size_ret)
{
    if (!available()) {
        return CL_INVALID_OPERATION;
    }
    return p_clGetEventProfilingInfo(event, param_name, param_value_size, param_value, param_value_size_ret);
}

CL_API_ENTRY cl_int CL_API_CALL clGetKernelInfo(
    cl_kernel kernel,
    cl_kernel_info param_name,
    size_t param_value_size,
    void * param_value,
    size_t * param_value_size_ret)
{
    if (!available()) {
        return CL_INVALID_OPERATION;
    }
    return p_clGetKernelInfo(kernel, param_name, param_value_size, param_value, param_value_size_ret);
}

CL_API_ENTRY cl_int CL_API_CALL clGetMemObjectInfo(
    cl_mem memobj,
    cl_mem_info param_name,
    size_t param_value_size,
    void * param_value,
    size_t * param_value_size_ret)
{
    if (!available()) {
        return CL_INVALID_OPERATION;
    }
    return p_clGetMemObjectInfo(memobj, param_name, param_value_size, param_value, param_value_size_ret);
}

CL_API_ENTRY cl_int CL_API_CALL clGetPlatformIDs(
    cl_uint num_entries,
    cl_platform_id * platforms,
    cl_uint * num_platforms)
{
    if (!available()) {
        if (num_platforms) *num_platforms = 0;
        return CL_PLATFORM_NOT_FOUND_KHR;
    }
    return p_clGetPlatformIDs(num_entries, platforms, num_platforms);
}

CL_API_ENTRY cl_int CL_API_CALL clGetPlatformInfo(
    cl_platform_id platform,
    cl_platform_info param_name,
    size_t param_value_size,
    void * param_value,
    size_t * param_value_size_ret)
{
    if (!available()) {
        return CL_INVALID_OPERATION;
    }
    return p_clGetPlatformInfo(platform, param_name, param_value_size, param_value, param_value_size_ret);
}

CL_API_ENTRY cl_int CL_API_CALL clGetProgramBuildInfo(
    cl_program program,
    cl_device_id device,
    cl_program_build_info param_name,
    size_t param_value_size,
    void * param_value,
    size_t * param_value_size_ret)
{
    if (!available()) {
        return CL_INVALID_OPERATION;
    }
    return p_clGetProgramBuildInfo(program, device, param_name, param_value_size, param_value, param_value_size_ret);
}

CL_API_ENTRY cl_int CL_API_CALL clGetProgramInfo(
    cl_program program,
    cl_program_info param_name,
    size_t param_value_size,
    void * param_value,
    size_t * param_value_size_ret)
{
    if (!available()) {
        return CL_INVALID_OPERATION;
    }
    return p_clGetProgramInfo(program, param_name, param_value_size, param_value, param_value_size_ret);
}

CL_API_ENTRY cl_int CL_API_CALL clReleaseCommandQueue(
    cl_command_queue command_queue)
{
    if (!available()) {
        return CL_INVALID_OPERATION;
    }
    return p_clReleaseCommandQueue(command_queue);
}

CL_API_ENTRY cl_int CL_API_CALL clReleaseContext(
    cl_context context)
{
    if (!available()) {
        return CL_INVALID_OPERATION;
    }
    return p_clReleaseContext(context);
}

CL_API_ENTRY cl_int CL_API_CALL clReleaseDevice(
    cl_device_id device)
{
    if (!available()) {
        return CL_INVALID_OPERATION;
    }
    return p_clReleaseDevice(device);
}

CL_API_ENTRY cl_int CL_API_CALL clReleaseEvent(
    cl_event event)
{
    if (!available()) {
        return CL_INVALID_OPERATION;
    }
    return p_clReleaseEvent(event);
}

CL_API_ENTRY cl_int CL_API_CALL clReleaseKernel(
    cl_kernel kernel)
{
    if (!available()) {
        return CL_INVALID_OPERATION;
    }
    return p_clReleaseKernel(kernel);
}

CL_API_ENTRY cl_int CL_API_CALL clReleaseMemObject(
    cl_mem memobj)
{
    if (!available()) {
        return CL_INVALID_OPERATION;
    }
    return p_clReleaseMemObject(memobj);
}

CL_API_ENTRY cl_int CL_API_CALL clReleaseProgram(
    cl_program program)
{
    if (!available()) {
        return CL_INVALID_OPERATION;
    }
    return p_clReleaseProgram(program);
}

CL_API_ENTRY cl_int CL_API_CALL clRetainContext(
    cl_context context)
{
    if (!available()) {
        return CL_INVALID_OPERATION;
    }
    return p_clRetainContext(context);
}

CL_API_ENTRY cl_int CL_API_CALL clRetainDevice(
    cl_device_id device)
{
    if (!available()) {
        return CL_INVALID_OPERATION;
    }
    return p_clRetainDevice(device);
}

CL_API_ENTRY cl_int CL_API_CALL clRetainEvent(
    cl_event event)
{
    if (!available()) {
        return CL_INVALID_OPERATION;
    }
    return p_clRetainEvent(event);
}

CL_API_ENTRY cl_int CL_API_CALL clRetainMemObject(
    cl_mem memobj)
{
    if (!available()) {
        return CL_INVALID_OPERATION;
    }
    return p_clRetainMemObject(memobj);
}

CL_API_ENTRY cl_int CL_API_CALL clRetainProgram(
    cl_program program)
{
    if (!available()) {
        return CL_INVALID_OPERATION;
    }
    return p_clRetainProgram(program);
}

CL_API_ENTRY cl_int CL_API_CALL clSetKernelArg(
    cl_kernel kernel,
    cl_uint arg_index,
    size_t arg_size,
    const void * arg_value)
{
    if (!available()) {
        return CL_INVALID_OPERATION;
    }
    return p_clSetKernelArg(kernel, arg_index, arg_size, arg_value);
}

CL_API_ENTRY cl_int CL_API_CALL clWaitForEvents(
    cl_uint num_events,
    const cl_event * event_list)
{
    if (!available()) {
        return CL_INVALID_OPERATION;
    }
    return p_clWaitForEvents(num_events, event_list);
}
