// Tuned SGEMM kernels for the BeagleY-AI GPU (job 06, 2026-12-21). Standalone: gemmv (the E370 kernel, control), gemm8x4, gemm8x8.
// usage: [LX=16 LY=16] bench_tuned N [kernel]   (LX LY set the work-group size; unset lets the driver pick)
// usage: bench_tuned N [kernel]    prints RESULT,sgemm_gpu,<run>,<GFLOPS>,GFLOPS,<extra>   (3 runs; kernel time = median of 3 launches)
#define CL_TARGET_OPENCL_VERSION 120
#define CL_USE_DEPRECATED_OPENCL_1_2_APIS
#include <CL/cl.h>
#include <Eigen/Dense>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include <algorithm>
#include <cmath>
static void CK(cl_int e, const char* w){ if(e){ fprintf(stderr,"CL error %d at %s\n",e,w); exit(1);} }
static double tempC(){ FILE*f=fopen("/sys/class/thermal/thermal_zone0/temp","r"); long t=0; if(f){ if(fscanf(f,"%ld",&t)!=1) t=0; fclose(f);} return t/1000.0; }
static double cpuMHz(){ FILE*f=fopen("/sys/devices/system/cpu/cpu0/cpufreq/scaling_cur_freq","r"); long t=0; if(f){ if(fscanf(f,"%ld",&t)!=1) t=0; fclose(f);} return t/1000.0; }
static double evms(cl_event ev){ cl_ulong a,b; clGetEventProfilingInfo(ev,CL_PROFILING_COMMAND_START,8,&a,nullptr); clGetEventProfilingInfo(ev,CL_PROFILING_COMMAND_END,8,&b,nullptr); return (b-a)*1e-6; }
static double med(std::vector<double> v){ std::sort(v.begin(),v.end()); return v[v.size()/2]; }
static const char* SRC = R"CLC(
typedef float T; typedef float4 T4;
// no local memory (the BXS-4-64 reports only 4 KiB): each work item computes a 4 row x 4 column block with vector loads of B
__kernel void gemmv(const int N, __global const T* A, __global const T* B, __global T* C){
  int col=get_global_id(0)*4, row=get_global_id(1)*4;
  T4 a0=(T4)(0),a1=(T4)(0),a2=(T4)(0),a3=(T4)(0);
  for(int k=0;k<N;k++){
    T4 b=*((__global const T4*)(B+k*N+col));
    a0=fma((T4)(A[row*N+k]),b,a0); a1=fma((T4)(A[(row+1)*N+k]),b,a1);
    a2=fma((T4)(A[(row+2)*N+k]),b,a2); a3=fma((T4)(A[(row+3)*N+k]),b,a3);
  }
  *((__global T4*)(C+row*N+col))=a0; *((__global T4*)(C+(row+1)*N+col))=a1; *((__global T4*)(C+(row+2)*N+col))=a2; *((__global T4*)(C+(row+3)*N+col))=a3;
}
// Draft kernels for job 06 (not compiled yet). Same row-major N x N SGEMM as bench_cl.cpp's gemmv, bigger register blocks.
// N must be a multiple of 8. Global size: gemm8x4 -> (N/4, N/8); gemm8x8 -> (N/8, N/8).

__kernel void gemm8x4(const int N, __global const T* A, __global const T* B, __global T* C){
  int col = get_global_id(0) * 4, row = get_global_id(1) * 8;
  T4 a0=(T4)(0),a1=(T4)(0),a2=(T4)(0),a3=(T4)(0),a4=(T4)(0),a5=(T4)(0),a6=(T4)(0),a7=(T4)(0);
  for (int k = 0; k < N; k += 4) {
    for (int u = 0; u < 4; u++) {
      T4 b = *((__global const T4*)(B + (k + u) * N + col));
      a0 = fma((T4)(A[(row+0)*N + k+u]), b, a0); a1 = fma((T4)(A[(row+1)*N + k+u]), b, a1);
      a2 = fma((T4)(A[(row+2)*N + k+u]), b, a2); a3 = fma((T4)(A[(row+3)*N + k+u]), b, a3);
      a4 = fma((T4)(A[(row+4)*N + k+u]), b, a4); a5 = fma((T4)(A[(row+5)*N + k+u]), b, a5);
      a6 = fma((T4)(A[(row+6)*N + k+u]), b, a6); a7 = fma((T4)(A[(row+7)*N + k+u]), b, a7);
    }
  }
  *((__global T4*)(C + (row+0)*N + col)) = a0; *((__global T4*)(C + (row+1)*N + col)) = a1;
  *((__global T4*)(C + (row+2)*N + col)) = a2; *((__global T4*)(C + (row+3)*N + col)) = a3;
  *((__global T4*)(C + (row+4)*N + col)) = a4; *((__global T4*)(C + (row+5)*N + col)) = a5;
  *((__global T4*)(C + (row+6)*N + col)) = a6; *((__global T4*)(C + (row+7)*N + col)) = a7;
}

// 8 rows x 8 columns: two float4 of B per k, 16 accumulators
__kernel void gemm8x8(const int N, __global const T* A, __global const T* B, __global T* C){
  int col = get_global_id(0) * 8, row = get_global_id(1) * 8;
  T4 c[8][2];
  for (int i = 0; i < 8; i++) { c[i][0] = (T4)(0); c[i][1] = (T4)(0); }
  for (int k = 0; k < N; k++) {
    T4 b0 = *((__global const T4*)(B + k * N + col)), b1 = *((__global const T4*)(B + k * N + col + 4));
    for (int i = 0; i < 8; i++) { T a = A[(row + i) * N + k]; c[i][0] = fma((T4)(a), b0, c[i][0]); c[i][1] = fma((T4)(a), b1, c[i][1]); }
  }
  for (int i = 0; i < 8; i++) { *((__global T4*)(C + (row+i)*N + col)) = c[i][0]; *((__global T4*)(C + (row+i)*N + col + 4)) = c[i][1]; }
}
)CLC";

int main(int argc,char**argv){
  int N=argc>1?atoi(argv[1]):1024; const char* only=argc>2?argv[2]:"all"; int runs=3;
  cl_platform_id pl; cl_int e; CK(clGetPlatformIDs(1,&pl,nullptr),"plat"); cl_device_id dev; CK(clGetDeviceIDs(pl,CL_DEVICE_TYPE_GPU,1,&dev,nullptr),"dev");
  cl_context ctx=clCreateContext(nullptr,1,&dev,nullptr,nullptr,&e); CK(e,"ctx"); cl_command_queue q=clCreateCommandQueue(ctx,dev,CL_QUEUE_PROFILING_ENABLE,&e); CK(e,"q");
  cl_program p=clCreateProgramWithSource(ctx,1,&SRC,nullptr,&e); CK(e,"prog"); e=clBuildProgram(p,1,&dev,"",nullptr,nullptr);
  if(e){ size_t n; clGetProgramBuildInfo(p,dev,CL_PROGRAM_BUILD_LOG,0,nullptr,&n); std::vector<char> l(n+1); clGetProgramBuildInfo(p,dev,CL_PROGRAM_BUILD_LOG,n,l.data(),nullptr); fprintf(stderr,"build log: %s\n",l.data()); return 2; }
  size_t n2=(size_t)N*N; Eigen::MatrixXf A=Eigen::MatrixXf::Random(N,N), B=Eigen::MatrixXf::Random(N,N), Cc=A*B;
  Eigen::Matrix<float,-1,-1,Eigen::RowMajor> Ar=A, Br=B, Cref=Cc; double flop=2.0*N*N*N;
  const char* names[3]={"gemmv","gemm8x4","gemm8x8"}; size_t gx[3]={(size_t)N/4,(size_t)N/4,(size_t)N/8}, gy[3]={(size_t)N/4,(size_t)N/8,(size_t)N/8};
  cl_mem dA=clCreateBuffer(ctx,CL_MEM_READ_ONLY,n2*4,nullptr,&e),dB=clCreateBuffer(ctx,CL_MEM_READ_ONLY,n2*4,nullptr,&e),dC=clCreateBuffer(ctx,CL_MEM_WRITE_ONLY,n2*4,nullptr,&e);
  CK(clEnqueueWriteBuffer(q,dA,CL_TRUE,0,n2*4,Ar.data(),0,nullptr,nullptr),"wA"); CK(clEnqueueWriteBuffer(q,dB,CL_TRUE,0,n2*4,Br.data(),0,nullptr,nullptr),"wB");
  std::vector<float> hc(n2);
  for(int k=0;k<3;k++){ if(strcmp(only,"all")&&strcmp(only,names[k])) continue;
    cl_kernel kr=clCreateKernel(p,names[k],&e); CK(e,"kern"); int NN=N;
    clSetKernelArg(kr,0,4,&NN); clSetKernelArg(kr,1,sizeof(cl_mem),&dA); clSetKernelArg(kr,2,sizeof(cl_mem),&dB); clSetKernelArg(kr,3,sizeof(cl_mem),&dC);
    size_t g[2]={gx[k],gy[k]}; size_t lx=getenv("LX")?atoi(getenv("LX")):0, ly=getenv("LY")?atoi(getenv("LY")):0; size_t loc[2]={lx,ly}; const size_t* lp=lx?loc:nullptr;
    for(int r=0;r<runs;r++){ double t0=tempC(); std::vector<double> kt;
      for(int i=0;i<3;i++){ cl_event ev; CK(clEnqueueNDRangeKernel(q,kr,2,nullptr,g,lp,0,nullptr,&ev),"nd"); CK(clWaitForEvents(1,&ev),"wait"); kt.push_back(evms(ev)); }
      CK(clEnqueueReadBuffer(q,dC,CL_TRUE,0,n2*4,hc.data(),0,nullptr,nullptr),"rC");
      double err=0; for(size_t i=0;i<n2;i++) err=std::max(err,(double)fabsf(hc[i]-Cref.data()[i]));
      double m=med(kt); printf("RESULT,sgemm_gpu,%d,%.4f,GFLOPS,N=%d;kernel=%s;local=%zux%zu;kernel_ms=%.2f;maxabserr=%.3g;temp_start=%.1f;temp_end=%.1f;cpu_mhz_end=%.0f\n",r+1,flop/m/1e6,N,names[k],lx,ly,m,err,t0,tempC(),cpuMHz()); fflush(stdout); }
    clReleaseKernel(kr); }
  return 0; }
