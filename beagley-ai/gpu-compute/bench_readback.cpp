// GPU read-back variants on the BeagleY-AI (PowerVR BXS-4-64, OpenCL 1.2), 16 MB, median of 10 per variant.
// Each read follows a GPU kernel that rewrites the buffer (so the device copy is the only valid one) and is checked.
// Expectation (written before the run): every CPU read of GPU-visible memory runs near 0.1 GB/s because the mapping is
// uncached for the A53; USE_HOST_PTR with ordinary memory is the only variant that could reach memcpy speed.
#define CL_TARGET_OPENCL_VERSION 120
#define CL_USE_DEPRECATED_OPENCL_1_2_APIS
#include <CL/cl.h>
#include <arm_neon.h>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include <algorithm>
static const char* SRC="__kernel void fill(__global uchar* p, uchar k){ size_t g=get_global_id(0); p[g]=(uchar)(g)^k; }";
using Clk = std::chrono::steady_clock;
static double ms(Clk::time_point a, Clk::time_point b){ return std::chrono::duration<double,std::milli>(b-a).count(); }
static double med(std::vector<double> v){ std::sort(v.begin(),v.end()); return v[v.size()/2]; }
#define CK(e,w) do{ cl_int _e=(e); if(_e){ fprintf(stderr,"CL error %d at %s\n",_e,w); exit(1);} }while(0)
static double tempC(){ FILE*f=fopen("/sys/class/thermal/thermal_zone0/temp","r"); long t=0; if(f){ if(fscanf(f,"%ld",&t)!=1) t=0; fclose(f);} return t/1000.0; }
static void neon_copy(uint8_t*d,const uint8_t*s,size_t n){ for(size_t i=0;i<n;i+=64){ uint8x16x4_t v=vld1q_u8_x4(s+i); vst1q_u8_x4(d+i,v);} }
int main(int argc,char**argv){
  int runs=argc>1?atoi(argv[1]):3; size_t MB=16, n=MB<<20; cl_int e;
  cl_platform_id p; CK(clGetPlatformIDs(1,&p,nullptr),"plat"); cl_device_id dev; CK(clGetDeviceIDs(p,CL_DEVICE_TYPE_GPU,1,&dev,nullptr),"dev");
  cl_context ctx=clCreateContext(nullptr,1,&dev,nullptr,nullptr,&e); CK(e,"ctx"); cl_command_queue q=clCreateCommandQueue(ctx,dev,0,&e); CK(e,"q");
  std::vector<uint8_t> h(n,7); uint8_t* h2=(uint8_t*)aligned_alloc(4096,n); uint8_t* hp=(uint8_t*)aligned_alloc(4096,n); memset(hp,5,n);
  cl_mem dd=clCreateBuffer(ctx,CL_MEM_READ_WRITE,n,nullptr,&e); CK(e,"dd");
  cl_mem dz=clCreateBuffer(ctx,CL_MEM_READ_WRITE|CL_MEM_ALLOC_HOST_PTR,n,nullptr,&e); CK(e,"dz");
  cl_mem du=clCreateBuffer(ctx,CL_MEM_READ_WRITE|CL_MEM_USE_HOST_PTR,n,hp,&e); CK(e,"du");
  CK(clEnqueueWriteBuffer(q,dd,CL_TRUE,0,n,h.data(),0,nullptr,nullptr),"w"); CK(clEnqueueWriteBuffer(q,dz,CL_TRUE,0,n,h.data(),0,nullptr,nullptr),"wz");
  cl_program pr=clCreateProgramWithSource(ctx,1,&SRC,nullptr,&e); CK(e,"prog"); CK(clBuildProgram(pr,1,&dev,"",nullptr,nullptr),"build"); cl_kernel kf=clCreateKernel(pr,"fill",&e); CK(e,"kern");
  // the GPU rewrites the buffer before every timed read, so the device copy is the only valid one; each read is checked.
  int kk=0; size_t gsz=n; auto gpu_fill=[&](cl_mem m){ kk++; unsigned char k=(unsigned char)kk; clSetKernelArg(kf,0,sizeof(cl_mem),&m); clSetKernelArg(kf,1,1,&k); CK(clEnqueueNDRangeKernel(q,kf,1,nullptr,&gsz,nullptr,0,nullptr,nullptr),"nd"); clFinish(q); return k; };
  auto check=[&](const uint8_t* b,unsigned char k,const char* w){ for(size_t i=0;i<n;i+=4093) if(b[i]!=(uint8_t)((uint8_t)i^k)){ fprintf(stderr,"DATA MISMATCH %s at %zu\n",w,i); exit(2);} };
  for(int r=0;r<runs;r++){
    std::vector<double> v[8]; double t0=tempC();
    for(int i=0;i<10;i++){
      unsigned char k=gpu_fill(dd); auto a=Clk::now(); CK(clEnqueueReadBuffer(q,dd,CL_TRUE,0,n,h2,0,nullptr,nullptr),"rd"); v[0].push_back(ms(a,Clk::now())); check(h2,k,"ReadBuffer");
      k=gpu_fill(dd); a=Clk::now(); void*pp=clEnqueueMapBuffer(q,dd,CL_TRUE,CL_MAP_READ,0,n,0,nullptr,nullptr,&e); CK(e,"m1"); v[1].push_back(ms(a,Clk::now())); // map only, device buffer
      auto b=Clk::now(); memcpy(h2,pp,n); v[2].push_back(ms(b,Clk::now())); check(h2,k,"memcpy dev"); // memcpy out of the mapping
      clEnqueueUnmapMemObject(q,dd,pp,0,nullptr,nullptr); clFinish(q);
      k=gpu_fill(dz); a=Clk::now(); pp=clEnqueueMapBuffer(q,dz,CL_TRUE,CL_MAP_READ,0,n,0,nullptr,nullptr,&e); CK(e,"m2"); v[3].push_back(ms(a,Clk::now())); // map only, ALLOC_HOST_PTR
      b=Clk::now(); memcpy(h2,pp,n); v[4].push_back(ms(b,Clk::now())); check(h2,k,"memcpy ahp");
      b=Clk::now(); neon_copy(h2,(const uint8_t*)pp,n); v[5].push_back(ms(b,Clk::now())); check(h2,k,"neon"); // 64-byte NEON loads out of the mapping
      clEnqueueUnmapMemObject(q,dz,pp,0,nullptr,nullptr); clFinish(q);
      k=gpu_fill(du); a=Clk::now(); pp=clEnqueueMapBuffer(q,du,CL_TRUE,CL_MAP_READ,0,n,0,nullptr,nullptr,&e); CK(e,"m3"); memcpy(h2,pp,n); v[6].push_back(ms(a,Clk::now())); check(h2,k,"use_host_ptr"); // USE_HOST_PTR: map + memcpy
      clEnqueueUnmapMemObject(q,du,pp,0,nullptr,nullptr); clFinish(q);
      a=Clk::now(); memcpy(h2,hp,n); v[7].push_back(ms(a,Clk::now())); // plain memory reference
    }
    const char* nm[8]={"ReadBuffer_into_aligned_host","Map_READ_device_buffer_map_only","memcpy_out_of_mapped_device_buffer","Map_READ_ALLOC_HOST_PTR_map_only",
      "memcpy_out_of_mapped_ALLOC_HOST_PTR","NEON_ld1x4_out_of_mapped_ALLOC_HOST_PTR","Map_READ_USE_HOST_PTR_plus_memcpy","plain_memcpy_reference"};
    for(int k=0;k<8;k++) printf("%s,%d,%.1f,MB/s,median_ms=%.2f;temp_start=%.1f\n",nm[k],r+1,MB/med(v[k])*1000,med(v[k]),t0);
  }
}
