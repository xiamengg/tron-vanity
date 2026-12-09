#include "ocl.h"
#include <windows.h>
#include <cstring>
#include <cstdio>

OclApi g_ocl;

static FARPROC sym(HMODULE h, const char* n) {
    FARPROC p = GetProcAddress(h, n);
    return p;
}

bool oclLoad() {
    if (g_ocl.loaded) return true;
    HMODULE h = LoadLibraryA("OpenCL.dll");
    if (!h) { g_ocl.err = "cannot load OpenCL.dll"; return false; }
    #define GET(name) g_ocl.name = (decltype(g_ocl.name))sym(h, #name); if(!g_ocl.name){ g_ocl.err = "missing OpenCL symbol: " #name; return false; }
    GET(clGetPlatformIDs)
    GET(clGetPlatformInfo)
    GET(clGetDeviceIDs)
    GET(clGetDeviceInfo)
    GET(clCreateContext)
    GET(clCreateCommandQueue)
    GET(clCreateBuffer)
    GET(clEnqueueWriteBuffer)
    GET(clEnqueueReadBuffer)
    GET(clCreateProgramWithSource)
    GET(clBuildProgram)
    GET(clGetProgramBuildInfo)
    GET(clCreateKernel)
    GET(clSetKernelArg)
    GET(clEnqueueNDRangeKernel)
    GET(clFlush)
    GET(clFinish)
    GET(clReleaseKernel)
    GET(clReleaseProgram)
    GET(clReleaseMemObject)
    GET(clReleaseCommandQueue)
    GET(clReleaseContext)
    #undef GET
    g_ocl.loaded = true;
    return true;
}

std::string oclErr(cl_int e) {
    switch (e) {
        case 0: return "CL_SUCCESS";
        case -1: return "CL_DEVICE_NOT_FOUND";
        case -2: return "CL_DEVICE_NOT_AVAILABLE";
        case -3: return "CL_COMPILER_NOT_AVAILABLE";
        case -4: return "CL_MEM_OBJECT_ALLOCATION_FAILURE";
        case -5: return "CL_OUT_OF_RESOURCES";
        case -6: return "CL_OUT_OF_HOST_MEMORY";
        case -7: return "CL_PROFILING_INFO_NOT_AVAILABLE";
        case -8: return "CL_MEM_COPY_OVERLAP";
        case -9: return "CL_IMAGE_FORMAT_MISMATCH";
        case -10: return "CL_IMAGE_FORMAT_NOT_SUPPORTED";
        case -11: return "CL_BUILD_PROGRAM_FAILURE";
        case -12: return "CL_MAP_FAILURE";
        case -30: return "CL_INVALID_VALUE";
        case -31: return "CL_INVALID_DEVICE_TYPE";
        case -32: return "CL_INVALID_PLATFORM";
        case -33: return "CL_INVALID_DEVICE";
        case -34: return "CL_INVALID_CONTEXT";
        case -35: return "CL_INVALID_QUEUE_PROPERTIES";
        case -36: return "CL_INVALID_COMMAND_QUEUE";
        case -37: return "CL_INVALID_HOST_PTR";
        case -38: return "CL_INVALID_MEM_OBJECT";
        case -39: return "CL_INVALID_IMAGE_FORMAT_DESCRIPTOR";
        case -40: return "CL_INVALID_IMAGE_SIZE";
        case -41: return "CL_INVALID_SAMPLER";
        case -42: return "CL_INVALID_BINARY";
        case -43: return "CL_INVALID_BUILD_OPTIONS";
        case -44: return "CL_INVALID_PROGRAM";
        case -45: return "CL_INVALID_PROGRAM_EXECUTABLE";
        case -46: return "CL_INVALID_KERNEL_NAME";
        case -47: return "CL_INVALID_KERNEL_DEFINITION";
        case -48: return "CL_INVALID_KERNEL";
        case -49: return "CL_INVALID_ARG_INDEX";
        case -50: return "CL_INVALID_ARG_VALUE";
        case -51: return "CL_INVALID_ARG_SIZE";
        case -52: return "CL_INVALID_KERNEL_ARGS";
        case -53: return "CL_INVALID_WORK_DIMENSION";
        case -54: return "CL_INVALID_WORK_GROUP_SIZE";
        case -55: return "CL_INVALID_WORK_ITEM_SIZE";
        case -56: return "CL_INVALID_GLOBAL_OFFSET";
        case -57: return "CL_INVALID_EVENT_WAIT_LIST";
        case -58: return "CL_INVALID_EVENT";
        case -59: return "CL_INVALID_OPERATION";
        case -60: return "CL_INVALID_GL_OBJECT";
        case -61: return "CL_INVALID_BUFFER_SIZE";
        case -63: return "CL_INVALID_GLOBAL_WORK_SIZE";
        default: { char b[64]; snprintf(b, sizeof(b), "CL_ERROR_%d", (int)e); return b; }
    }
}

std::string oclInfoString(cl_device_id d, cl_uint param) {
    size_t n = 0;
    if (g_ocl.clGetDeviceInfo(d, param, 0, nullptr, &n) != CL_SUCCESS || n == 0) return "";
    std::string s(n, 0);
    g_ocl.clGetDeviceInfo(d, param, n, &s[0], &n);
    while (!s.empty() && s.back() == 0) s.pop_back();
    return s;
}
cl_ulong oclInfoULong(cl_device_id d, cl_uint param) {
    cl_ulong v = 0;
    g_ocl.clGetDeviceInfo(d, param, sizeof(v), &v, nullptr);
    return v;
}
cl_uint oclInfoUInt(cl_device_id d, cl_uint param) {
    cl_uint v = 0;
    g_ocl.clGetDeviceInfo(d, param, sizeof(v), &v, nullptr);
    return v;
}
std::vector<cl_device_id> oclGetGPUDevices() {
    std::vector<cl_device_id> out;
    oclLoad();
    cl_uint np = 0;
    if (g_ocl.clGetPlatformIDs(0, nullptr, &np) != CL_SUCCESS) return out;
    std::vector<cl_platform_id> ps(np);
    g_ocl.clGetPlatformIDs(np, ps.data(), nullptr);
    for (auto p : ps) {
        cl_uint nd = 0;
        if (g_ocl.clGetDeviceIDs(p, CL_DEVICE_TYPE_GPU, 0, nullptr, &nd) != CL_SUCCESS) continue;
        std::vector<cl_device_id> ds(nd);
        g_ocl.clGetDeviceIDs(p, CL_DEVICE_TYPE_GPU, nd, ds.data(), nullptr);
        out.insert(out.end(), ds.begin(), ds.end());
    }
    return out;
}
