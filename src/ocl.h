#ifndef OCL_H
#define OCL_H
// Minimal OpenCL 1.2 declarations + runtime loader (no SDK required).
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

typedef int32_t  cl_int;
typedef uint32_t cl_uint;
typedef uint64_t cl_ulong;
typedef uint8_t  cl_uchar;
typedef struct { cl_ulong x, y, z, w; } cl_ulong4;
typedef uint64_t cl_bitfield;
typedef cl_bitfield cl_mem_flags;
typedef cl_bitfield cl_device_type;
typedef cl_bitfield cl_command_queue_properties;
typedef cl_bitfield cl_program_build_info_dummy;
struct _cl_platform_id; typedef _cl_platform_id* cl_platform_id;
struct _cl_device_id;   typedef _cl_device_id*   cl_device_id;
struct _cl_context;     typedef _cl_context*     cl_context;
struct _cl_command_queue; typedef _cl_command_queue* cl_command_queue;
struct _cl_mem;         typedef _cl_mem*         cl_mem;
struct _cl_program;     typedef _cl_program*     cl_program;
struct _cl_kernel;      typedef _cl_kernel*      cl_kernel;
struct _cl_event;       typedef _cl_event*       cl_event;

#define CL_SUCCESS                      0
#define CL_DEVICE_TYPE_GPU              (1u << 2)
#define CL_DEVICE_TYPE_ALL              0xFFFFFFFFu
#define CL_MEM_READ_WRITE               (1u << 0)
#define CL_MEM_WRITE_ONLY               (1u << 1)
#define CL_MEM_READ_ONLY                (1u << 2)
#define CL_MEM_COPY_HOST_PTR            (1u << 5)
#define CL_MEM_HOST_READ_ONLY           (1u << 8)
#define CL_MEM_HOST_WRITE_ONLY          (1u << 7)
#define CL_MEM_HOST_NO_ACCESS           (1u << 9)
#define CL_PROGRAM_BUILD_LOG            0x1183
#define CL_DEVICE_NAME                  0x102B
#define CL_DEVICE_VENDOR                0x102C
#define CL_DEVICE_VERSION               0x102F
#define CL_DRIVER_VERSION               0x102D
#define CL_DEVICE_MAX_COMPUTE_UNITS     0x1002
#define CL_DEVICE_MAX_WORK_GROUP_SIZE   0x1004
#define CL_DEVICE_MAX_WORK_ITEM_SIZES   0x1005
#define CL_DEVICE_GLOBAL_MEM_SIZE       0x101F
#define CL_DEVICE_PLATFORM              0x1031

#ifdef _WIN32
#define CL_API_CALL __stdcall
#else
#define CL_API_CALL
#endif

struct OclApi {
    cl_int  (CL_API_CALL *clGetPlatformIDs)(cl_uint, cl_platform_id*, cl_uint*);
    cl_int  (CL_API_CALL *clGetPlatformInfo)(cl_platform_id, cl_uint, size_t, void*, size_t*);
    cl_int  (CL_API_CALL *clGetDeviceIDs)(cl_platform_id, cl_device_type, cl_uint, cl_device_id*, cl_uint*);
    cl_int  (CL_API_CALL *clGetDeviceInfo)(cl_device_id, cl_uint, size_t, void*, size_t*);
    cl_context (CL_API_CALL *clCreateContext)(const cl_int*, cl_uint, const cl_device_id*, void (*)(const char*, const void*, size_t, void*), void*, cl_int*);
    cl_command_queue (CL_API_CALL *clCreateCommandQueue)(cl_context, cl_device_id, cl_command_queue_properties, cl_int*);
    cl_mem (CL_API_CALL *clCreateBuffer)(cl_context, cl_mem_flags, size_t, void*, cl_int*);
    cl_int  (CL_API_CALL *clEnqueueWriteBuffer)(cl_command_queue, cl_mem, cl_uint, size_t, size_t, const void*, cl_uint, const cl_event*, cl_event*);
    cl_int  (CL_API_CALL *clEnqueueReadBuffer)(cl_command_queue, cl_mem, cl_uint, size_t, size_t, void*, cl_uint, const cl_event*, cl_event*);
    cl_program (CL_API_CALL *clCreateProgramWithSource)(cl_context, cl_uint, const char**, const size_t*, cl_int*);
    cl_int  (CL_API_CALL *clBuildProgram)(cl_program, cl_uint, const cl_device_id*, const char*, void (*)(cl_program, void*), void*);
    cl_int  (CL_API_CALL *clGetProgramBuildInfo)(cl_program, cl_device_id, cl_uint, size_t, void*, size_t*);
    cl_kernel (CL_API_CALL *clCreateKernel)(cl_program, const char*, cl_int*);
    cl_int  (CL_API_CALL *clSetKernelArg)(cl_kernel, cl_uint, size_t, const void*);
    cl_int  (CL_API_CALL *clEnqueueNDRangeKernel)(cl_command_queue, cl_kernel, cl_uint, const size_t*, const size_t*, const size_t*, cl_uint, const cl_event*, cl_event*);
    cl_int  (CL_API_CALL *clFlush)(cl_command_queue);
    cl_int  (CL_API_CALL *clFinish)(cl_command_queue);
    cl_int  (CL_API_CALL *clReleaseKernel)(cl_kernel);
    cl_int  (CL_API_CALL *clReleaseProgram)(cl_program);
    cl_int  (CL_API_CALL *clReleaseMemObject)(cl_mem);
    cl_int  (CL_API_CALL *clReleaseCommandQueue)(cl_command_queue);
    cl_int  (CL_API_CALL *clReleaseContext)(cl_context);
    bool loaded = false;
    std::string err;
};

extern OclApi g_ocl;
bool oclLoad();
std::string oclErr(cl_int e);
std::string oclInfoString(cl_device_id d, cl_uint param);
cl_ulong oclInfoULong(cl_device_id d, cl_uint param);
cl_uint oclInfoUInt(cl_device_id d, cl_uint param);
std::vector<cl_device_id> oclGetGPUDevices();

#endif
