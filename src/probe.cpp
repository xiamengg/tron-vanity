#include "ocl.h"
#include <cstdio>
#include <cstring>
#include <vector>

int main() {
    if (!oclLoad()) { printf("oclLoad failed: %s\n", g_ocl.err.c_str()); return 1; }
    auto devs = oclGetGPUDevices();
    printf("GPU devices: %zu\n", devs.size());
    for (size_t i=0;i<devs.size();++i){
        printf("  [%zu] %s | %s | %s | CUs=%u\n", i,
            oclInfoString(devs[i], CL_DEVICE_NAME).c_str(),
            oclInfoString(devs[i], CL_DEVICE_VENDOR).c_str(),
            oclInfoString(devs[i], CL_DEVICE_VERSION).c_str(),
            oclInfoUInt(devs[i], CL_DEVICE_MAX_COMPUTE_UNITS));
    }
    if (devs.empty()) return 1;
    // minimal kernel test: out[i] = in[i]*2+1
    cl_int err=0;
    cl_context ctx = g_ocl.clCreateContext(nullptr,1,&devs[0],nullptr,nullptr,&err);
    if(!ctx){ printf("clCreateContext: %s\n", oclErr(err).c_str()); return 1; }
    cl_command_queue q = g_ocl.clCreateCommandQueue(ctx,devs[0],0,&err);
    const char* src = "__kernel void twiddle(__global const uint* in, __global uint* out){ size_t i=get_global_id(0); out[i]=in[i]*2+1; }";
    cl_program prog = g_ocl.clCreateProgramWithSource(ctx,1,&src,nullptr,&err);
    if(!prog){ printf("program: %s\n", oclErr(err).c_str()); return 1; }
    err = g_ocl.clBuildProgram(prog,1,&devs[0],"",nullptr,nullptr);
    if(err!=CL_SUCCESS){
        size_t n=0; g_ocl.clGetProgramBuildInfo(prog,devs[0],CL_PROGRAM_BUILD_LOG,0,nullptr,&n);
        std::string log(n,0); g_ocl.clGetProgramBuildInfo(prog,devs[0],CL_PROGRAM_BUILD_LOG,n,&log[0],&n);
        printf("build failed (%d): %s\n", err, log.c_str()); return 1;
    }
    cl_kernel k = g_ocl.clCreateKernel(prog,"twiddle",&err);
    const cl_uint N=1024;
    std::vector<cl_uint> in(N), out(N);
    for(cl_uint i=0;i<N;i++) in[i]=i;
    cl_mem bi = g_ocl.clCreateBuffer(ctx,CL_MEM_READ_ONLY|CL_MEM_COPY_HOST_PTR,N*4,in.data(),&err);
    cl_mem bo = g_ocl.clCreateBuffer(ctx,CL_MEM_WRITE_ONLY,N*4,nullptr,&err);
    g_ocl.clSetKernelArg(k,0,sizeof(cl_mem),&bi);
    g_ocl.clSetKernelArg(k,1,sizeof(cl_mem),&bo);
    size_t gs=N;
    err = g_ocl.clEnqueueNDRangeKernel(q,k,1,nullptr,&gs,nullptr,0,nullptr,nullptr);
    err = g_ocl.clFinish(q);
    err = g_ocl.clEnqueueReadBuffer(q,bo,1,0,N*4,out.data(),0,nullptr,nullptr);
    int bad=0; for(cl_uint i=0;i<N;i++) if(out[i]!=in[i]*2+1) bad++;
    printf("kernel result: %s (bad=%d)\n", bad==0?"OK":"MISMATCH", bad);
    return bad==0?0:2;
}
