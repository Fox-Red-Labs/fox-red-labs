// 1D complex FFT (fp32): VkFFT 1.3.4 (OpenCL backend) on the BXS-4-64 vs Eigen's FFT module (kissfft, one thread) on the A53.
#define CL_TARGET_OPENCL_VERSION 120
#define CL_USE_DEPRECATED_OPENCL_1_2_APIS
#define VKFFT_BACKEND 3
#include <CL/cl.h>
#include "vkFFT.h"
#include <unsupported/Eigen/FFT>
#include <chrono>
#include <complex>
#include <cstdio>
#include <vector>
#include <algorithm>
#include <cmath>
using Clk = std::chrono::steady_clock;
static double ms(Clk::time_point a, Clk::time_point b){ return std::chrono::duration<double,std::milli>(b-a).count(); }
static double tempC(){ FILE*f=fopen("/sys/class/thermal/thermal_zone0/temp","r"); long t=0; if(f){ if(fscanf(f,"%ld",&t)!=1) t=0; fclose(f);} return t/1000.0; }
static double med(std::vector<double> v){ std::sort(v.begin(),v.end()); return v[v.size()/2]; }
int main(int argc,char**argv){
  cl_int e; cl_platform_id pl; clGetPlatformIDs(1,&pl,nullptr); cl_device_id dev; clGetDeviceIDs(pl,CL_DEVICE_TYPE_GPU,1,&dev,nullptr);
  cl_context ctx=clCreateContext(nullptr,1,&dev,nullptr,nullptr,&e); cl_command_queue q=clCreateCommandQueue(ctx,dev,0,&e);
  for(int lg: {12,16,20}){
    uint64_t N=1ull<<lg; size_t bytes=N*8;
    std::vector<std::complex<float>> x(N), y(N), g(N); srand(1); for(auto&v:x) v={ (float)rand()/RAND_MAX-0.5f,(float)rand()/RAND_MAX-0.5f };
    Eigen::FFT<float> fft; fft.fwd(y,x);
    cl_mem buf=clCreateBuffer(ctx,CL_MEM_READ_WRITE,bytes,nullptr,&e);
    VkFFTConfiguration cfg={}; cfg.FFTdim=1; cfg.size[0]=N; cfg.platform=&pl; cfg.device=&dev; cfg.context=&ctx; cfg.buffer=&buf; cfg.bufferSize=&bytes; cfg.numberBatches=1;
    VkFFTApplication app={}; VkFFTResult r=initializeVkFFT(&app,cfg); if(r!=VKFFT_SUCCESS){ fprintf(stderr,"VkFFT init error %d for N=%llu\n",(int)r,(unsigned long long)N); continue; }
    VkFFTLaunchParams lp={}; lp.commandQueue=&q; lp.buffer=&buf;
    double flop=5.0*N*lg;
    for(int run=1;run<=3;run++){
      double t0=tempC(); std::vector<double> tc,tg;
      for(int i=0;i<10;i++){ auto a=Clk::now(); fft.fwd(y,x); auto b=Clk::now(); tc.push_back(ms(a,b)); }
      auto a=Clk::now(); clEnqueueWriteBuffer(q,buf,CL_TRUE,0,bytes,x.data(),0,nullptr,nullptr); auto b=Clk::now(); double h2d=ms(a,b);
      for(int i=0;i<20;i++){ clEnqueueWriteBuffer(q,buf,CL_TRUE,0,bytes,x.data(),0,nullptr,nullptr); a=Clk::now(); r=VkFFTAppend(&app,-1,&lp); clFinish(q); b=Clk::now(); tg.push_back(ms(a,b)); }
      a=Clk::now(); clEnqueueReadBuffer(q,buf,CL_TRUE,0,bytes,g.data(),0,nullptr,nullptr); b=Clk::now(); double d2h=ms(a,b);
      double err=0,mx=0; for(size_t i=0;i<N;i++){ err=std::max(err,(double)std::abs(g[i]-y[i])); mx=std::max(mx,(double)std::abs(y[i])); }
      printf("RESULT,fft_cpu_eigen_kissfft,%d,%.4f,ms,N=2^%d;GFLOPS=%.3f;temp_start=%.1f;temp_end=%.1f\n",run,med(tc),lg,flop/med(tc)/1e6,t0,tempC());
      printf("RESULT,fft_gpu_vkfft_opencl,%d,%.4f,ms,N=2^%d;GFLOPS=%.3f;h2d_ms=%.2f;d2h_ms=%.2f;maxabserr=%.3g;maxref=%.3g;temp_start=%.1f;temp_end=%.1f\n",run,med(tg),lg,flop/med(tg)/1e6,h2d,d2h,err,mx,t0,tempC()); fflush(stdout);
    }
    deleteVkFFT(&app); clReleaseMemObject(buf);
  }
}
