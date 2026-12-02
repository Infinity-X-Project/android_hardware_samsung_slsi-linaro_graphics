/* SPDX-License-Identifier: Apache-2.0 */
/* Synthetic provider for host tests only; never deploy. */
#define CL_TARGET_OPENCL_VERSION 300
#include <CL/cl.h>
#include <stdint.h>

#ifndef OMIT_clBuildProgram
CL_API_ENTRY cl_int CL_API_CALL clBuildProgram(cl_program program, cl_uint num_devices, const cl_device_id * device_list, const char * options, void (CL_CALLBACK * pfn_notify)(cl_program program, void * user_data), void * user_data)
{
    (void)program;
    (void)num_devices;
    (void)device_list;
    (void)options;
    (void)pfn_notify;
    (void)user_data;
    if (pfn_notify) pfn_notify(program, user_data);
    return CL_BUILD_PROGRAM_FAILURE;
}
#endif

#ifndef OMIT_clCreateBuffer
CL_API_ENTRY cl_mem CL_API_CALL clCreateBuffer(cl_context context, cl_mem_flags flags, size_t size, void * host_ptr, cl_int * errcode_ret)
{
    (void)context;
    (void)flags;
    (void)size;
    (void)host_ptr;
    (void)errcode_ret;
    if (errcode_ret) *errcode_ret = CL_INVALID_BUFFER_SIZE;
    return (cl_mem)(uintptr_t)size;
}
#endif

#ifndef OMIT_clCreateCommandQueueWithProperties
CL_API_ENTRY cl_command_queue CL_API_CALL clCreateCommandQueueWithProperties(cl_context context, cl_device_id device, const cl_queue_properties * properties, cl_int * errcode_ret)
{
    (void)context;
    (void)device;
    (void)properties;
    (void)errcode_ret;
    if (errcode_ret) *errcode_ret = CL_INVALID_VALUE;
    return NULL;
}
#endif

#ifndef OMIT_clCreateContext
CL_API_ENTRY cl_context CL_API_CALL clCreateContext(const cl_context_properties * properties, cl_uint num_devices, const cl_device_id * devices, void (CL_CALLBACK * pfn_notify)(const char * errinfo, const void * private_info, size_t cb, void * user_data), void * user_data, cl_int * errcode_ret)
{
    (void)properties;
    (void)num_devices;
    (void)devices;
    (void)pfn_notify;
    (void)user_data;
    (void)errcode_ret;
    if (errcode_ret) *errcode_ret = CL_INVALID_VALUE;
    return NULL;
}
#endif

#ifndef OMIT_clCreateContextFromType
CL_API_ENTRY cl_context CL_API_CALL clCreateContextFromType(const cl_context_properties * properties, cl_device_type device_type, void (CL_CALLBACK * pfn_notify)(const char * errinfo, const void * private_info, size_t cb, void * user_data), void * user_data, cl_int * errcode_ret)
{
    (void)properties;
    (void)device_type;
    (void)pfn_notify;
    (void)user_data;
    (void)errcode_ret;
    if (errcode_ret) *errcode_ret = CL_INVALID_VALUE;
    return NULL;
}
#endif

#ifndef OMIT_clCreateImage
CL_API_ENTRY cl_mem CL_API_CALL clCreateImage(cl_context context, cl_mem_flags flags, const cl_image_format * image_format, const cl_image_desc * image_desc, void * host_ptr, cl_int * errcode_ret)
{
    (void)context;
    (void)flags;
    (void)image_format;
    (void)image_desc;
    (void)host_ptr;
    (void)errcode_ret;
    if (errcode_ret) *errcode_ret = CL_INVALID_VALUE;
    return NULL;
}
#endif

#ifndef OMIT_clCreateKernel
CL_API_ENTRY cl_kernel CL_API_CALL clCreateKernel(cl_program program, const char * kernel_name, cl_int * errcode_ret)
{
    (void)program;
    (void)kernel_name;
    (void)errcode_ret;
    if (errcode_ret) *errcode_ret = CL_INVALID_VALUE;
    return NULL;
}
#endif

#ifndef OMIT_clCreateProgramWithBinary
CL_API_ENTRY cl_program CL_API_CALL clCreateProgramWithBinary(cl_context context, cl_uint num_devices, const cl_device_id * device_list, const size_t * lengths, const unsigned char ** binaries, cl_int * binary_status, cl_int * errcode_ret)
{
    (void)context;
    (void)num_devices;
    (void)device_list;
    (void)lengths;
    (void)binaries;
    (void)binary_status;
    (void)errcode_ret;
    if (binary_status) *binary_status = CL_INVALID_BINARY;
    if (errcode_ret) *errcode_ret = CL_INVALID_BINARY;
    return NULL;
}
#endif

#ifndef OMIT_clCreateProgramWithSource
CL_API_ENTRY cl_program CL_API_CALL clCreateProgramWithSource(cl_context context, cl_uint count, const char ** strings, const size_t * lengths, cl_int * errcode_ret)
{
    (void)context;
    (void)count;
    (void)strings;
    (void)lengths;
    (void)errcode_ret;
    if (errcode_ret) *errcode_ret = CL_INVALID_VALUE;
    return NULL;
}
#endif

#ifndef OMIT_clEnqueueCopyBuffer
CL_API_ENTRY cl_int CL_API_CALL clEnqueueCopyBuffer(cl_command_queue command_queue, cl_mem src_buffer, cl_mem dst_buffer, size_t src_offset, size_t dst_offset, size_t size, cl_uint num_events_in_wait_list, const cl_event * event_wait_list, cl_event * event)
{
    (void)command_queue;
    (void)src_buffer;
    (void)dst_buffer;
    (void)src_offset;
    (void)dst_offset;
    (void)size;
    (void)num_events_in_wait_list;
    (void)event_wait_list;
    (void)event;
    return CL_INVALID_VALUE;
}
#endif

#ifndef OMIT_clEnqueueFillBuffer
CL_API_ENTRY cl_int CL_API_CALL clEnqueueFillBuffer(cl_command_queue command_queue, cl_mem buffer, const void * pattern, size_t pattern_size, size_t offset, size_t size, cl_uint num_events_in_wait_list, const cl_event * event_wait_list, cl_event * event)
{
    (void)command_queue;
    (void)buffer;
    (void)pattern;
    (void)pattern_size;
    (void)offset;
    (void)size;
    (void)num_events_in_wait_list;
    (void)event_wait_list;
    (void)event;
    return CL_INVALID_VALUE;
}
#endif

#ifndef OMIT_clEnqueueNDRangeKernel
CL_API_ENTRY cl_int CL_API_CALL clEnqueueNDRangeKernel(cl_command_queue command_queue, cl_kernel kernel, cl_uint work_dim, const size_t * global_work_offset, const size_t * global_work_size, const size_t * local_work_size, cl_uint num_events_in_wait_list, const cl_event * event_wait_list, cl_event * event)
{
    (void)command_queue;
    (void)kernel;
    (void)work_dim;
    (void)global_work_offset;
    (void)global_work_size;
    (void)local_work_size;
    (void)num_events_in_wait_list;
    (void)event_wait_list;
    (void)event;
    return CL_INVALID_VALUE;
}
#endif

#ifndef OMIT_clEnqueueReadBuffer
CL_API_ENTRY cl_int CL_API_CALL clEnqueueReadBuffer(cl_command_queue command_queue, cl_mem buffer, cl_bool blocking_read, size_t offset, size_t size, void * ptr, cl_uint num_events_in_wait_list, const cl_event * event_wait_list, cl_event * event)
{
    (void)command_queue;
    (void)buffer;
    (void)blocking_read;
    (void)offset;
    (void)size;
    (void)ptr;
    (void)num_events_in_wait_list;
    (void)event_wait_list;
    (void)event;
    return CL_INVALID_VALUE;
}
#endif

#ifndef OMIT_clEnqueueWriteBuffer
CL_API_ENTRY cl_int CL_API_CALL clEnqueueWriteBuffer(cl_command_queue command_queue, cl_mem buffer, cl_bool blocking_write, size_t offset, size_t size, const void * ptr, cl_uint num_events_in_wait_list, const cl_event * event_wait_list, cl_event * event)
{
    (void)command_queue;
    (void)buffer;
    (void)blocking_write;
    (void)offset;
    (void)size;
    (void)ptr;
    (void)num_events_in_wait_list;
    (void)event_wait_list;
    (void)event;
    return CL_INVALID_VALUE;
}
#endif

#ifndef OMIT_clFlush
CL_API_ENTRY cl_int CL_API_CALL clFlush(cl_command_queue command_queue)
{
    (void)command_queue;
    return CL_INVALID_VALUE;
}
#endif

#ifndef OMIT_clGetContextInfo
CL_API_ENTRY cl_int CL_API_CALL clGetContextInfo(cl_context context, cl_context_info param_name, size_t param_value_size, void * param_value, size_t * param_value_size_ret)
{
    (void)context;
    (void)param_name;
    (void)param_value_size;
    (void)param_value;
    (void)param_value_size_ret;
    return CL_INVALID_VALUE;
}
#endif

#ifndef OMIT_clGetDeviceIDs
CL_API_ENTRY cl_int CL_API_CALL clGetDeviceIDs(cl_platform_id platform, cl_device_type device_type, cl_uint num_entries, cl_device_id * devices, cl_uint * num_devices)
{
    (void)platform;
    (void)device_type;
    (void)num_entries;
    (void)devices;
    (void)num_devices;
    return CL_INVALID_VALUE;
}
#endif

#ifndef OMIT_clGetDeviceInfo
CL_API_ENTRY cl_int CL_API_CALL clGetDeviceInfo(cl_device_id device, cl_device_info param_name, size_t param_value_size, void * param_value, size_t * param_value_size_ret)
{
    (void)device;
    (void)param_name;
    (void)param_value_size;
    (void)param_value;
    (void)param_value_size_ret;
    return CL_INVALID_VALUE;
}
#endif

#ifndef OMIT_clGetEventProfilingInfo
CL_API_ENTRY cl_int CL_API_CALL clGetEventProfilingInfo(cl_event event, cl_profiling_info param_name, size_t param_value_size, void * param_value, size_t * param_value_size_ret)
{
    (void)event;
    (void)param_name;
    (void)param_value_size;
    (void)param_value;
    (void)param_value_size_ret;
    return CL_INVALID_VALUE;
}
#endif

#ifndef OMIT_clGetKernelInfo
CL_API_ENTRY cl_int CL_API_CALL clGetKernelInfo(cl_kernel kernel, cl_kernel_info param_name, size_t param_value_size, void * param_value, size_t * param_value_size_ret)
{
    (void)kernel;
    (void)param_name;
    (void)param_value_size;
    (void)param_value;
    (void)param_value_size_ret;
    return CL_INVALID_VALUE;
}
#endif

#ifndef OMIT_clGetMemObjectInfo
CL_API_ENTRY cl_int CL_API_CALL clGetMemObjectInfo(cl_mem memobj, cl_mem_info param_name, size_t param_value_size, void * param_value, size_t * param_value_size_ret)
{
    (void)memobj;
    (void)param_name;
    (void)param_value_size;
    (void)param_value;
    (void)param_value_size_ret;
    return CL_INVALID_VALUE;
}
#endif

#ifndef OMIT_clGetPlatformIDs
CL_API_ENTRY cl_int CL_API_CALL clGetPlatformIDs(cl_uint num_entries, cl_platform_id * platforms, cl_uint * num_platforms)
{
    (void)num_entries;
    (void)platforms;
    (void)num_platforms;
    if (num_platforms) *num_platforms = 7;
    return CL_SUCCESS;
}
#endif

#ifndef OMIT_clGetPlatformInfo
CL_API_ENTRY cl_int CL_API_CALL clGetPlatformInfo(cl_platform_id platform, cl_platform_info param_name, size_t param_value_size, void * param_value, size_t * param_value_size_ret)
{
    (void)platform;
    (void)param_name;
    (void)param_value_size;
    (void)param_value;
    (void)param_value_size_ret;
    return CL_INVALID_VALUE;
}
#endif

#ifndef OMIT_clGetProgramBuildInfo
CL_API_ENTRY cl_int CL_API_CALL clGetProgramBuildInfo(cl_program program, cl_device_id device, cl_program_build_info param_name, size_t param_value_size, void * param_value, size_t * param_value_size_ret)
{
    (void)program;
    (void)device;
    (void)param_name;
    (void)param_value_size;
    (void)param_value;
    (void)param_value_size_ret;
    return CL_INVALID_VALUE;
}
#endif

#ifndef OMIT_clGetProgramInfo
CL_API_ENTRY cl_int CL_API_CALL clGetProgramInfo(cl_program program, cl_program_info param_name, size_t param_value_size, void * param_value, size_t * param_value_size_ret)
{
    (void)program;
    (void)param_name;
    (void)param_value_size;
    (void)param_value;
    (void)param_value_size_ret;
    return CL_INVALID_VALUE;
}
#endif

#ifndef OMIT_clReleaseCommandQueue
CL_API_ENTRY cl_int CL_API_CALL clReleaseCommandQueue(cl_command_queue command_queue)
{
    (void)command_queue;
    return CL_INVALID_VALUE;
}
#endif

#ifndef OMIT_clReleaseContext
CL_API_ENTRY cl_int CL_API_CALL clReleaseContext(cl_context context)
{
    (void)context;
    return CL_INVALID_VALUE;
}
#endif

#ifndef OMIT_clReleaseDevice
CL_API_ENTRY cl_int CL_API_CALL clReleaseDevice(cl_device_id device)
{
    (void)device;
    return CL_INVALID_VALUE;
}
#endif

#ifndef OMIT_clReleaseEvent
CL_API_ENTRY cl_int CL_API_CALL clReleaseEvent(cl_event event)
{
    (void)event;
    return CL_INVALID_VALUE;
}
#endif

#ifndef OMIT_clReleaseKernel
CL_API_ENTRY cl_int CL_API_CALL clReleaseKernel(cl_kernel kernel)
{
    (void)kernel;
    return CL_INVALID_VALUE;
}
#endif

#ifndef OMIT_clReleaseMemObject
CL_API_ENTRY cl_int CL_API_CALL clReleaseMemObject(cl_mem memobj)
{
    (void)memobj;
    return CL_INVALID_VALUE;
}
#endif

#ifndef OMIT_clReleaseProgram
CL_API_ENTRY cl_int CL_API_CALL clReleaseProgram(cl_program program)
{
    (void)program;
    return CL_INVALID_VALUE;
}
#endif

#ifndef OMIT_clRetainContext
CL_API_ENTRY cl_int CL_API_CALL clRetainContext(cl_context context)
{
    (void)context;
    return CL_INVALID_VALUE;
}
#endif

#ifndef OMIT_clRetainDevice
CL_API_ENTRY cl_int CL_API_CALL clRetainDevice(cl_device_id device)
{
    (void)device;
    return CL_INVALID_VALUE;
}
#endif

#ifndef OMIT_clRetainEvent
CL_API_ENTRY cl_int CL_API_CALL clRetainEvent(cl_event event)
{
    (void)event;
    return CL_INVALID_VALUE;
}
#endif

#ifndef OMIT_clRetainMemObject
CL_API_ENTRY cl_int CL_API_CALL clRetainMemObject(cl_mem memobj)
{
    (void)memobj;
    return CL_INVALID_VALUE;
}
#endif

#ifndef OMIT_clRetainProgram
CL_API_ENTRY cl_int CL_API_CALL clRetainProgram(cl_program program)
{
    (void)program;
    return CL_INVALID_VALUE;
}
#endif

#ifndef OMIT_clSetKernelArg
CL_API_ENTRY cl_int CL_API_CALL clSetKernelArg(cl_kernel kernel, cl_uint arg_index, size_t arg_size, const void * arg_value)
{
    (void)kernel;
    (void)arg_index;
    (void)arg_size;
    (void)arg_value;
    return CL_INVALID_VALUE;
}
#endif

#ifndef OMIT_clWaitForEvents
CL_API_ENTRY cl_int CL_API_CALL clWaitForEvents(cl_uint num_events, const cl_event * event_list)
{
    (void)num_events;
    (void)event_list;
    return CL_INVALID_VALUE;
}
#endif
