// OpenCL vs A53 NEON benchmark: SGEMM (fp32, fp16), 3x3 and 5x5 Gaussian blur on a 1080p image.
// CPU side: Eigen (GEMM), OpenCV (blur). GPU side: plain OpenCL kernels, no vendor tuning.
#define CL_TARGET_OPENCL_VERSION 120
#define CL_USE_DEPRECATED_OPENCL_1_2_APIS
#include <CL/cl.h>
#include <Eigen/Dense>
#include <opencv2/imgproc.hpp>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include <algorithm>
#include <cmath>
using Clk = std::chrono::steady_clock;
static double ms(Clk::time_point a, Clk::time_point b){ return std::chrono::duration<double,std::milli>(b-a).count(); }
static void CK(cl_int e, const char* w){ if(e){ fprintf(stderr,"CL error %d at %s\n",e,w); exit(1);} }
static double tempC(){ FILE*f=fopen("/sys/class/thermal/thermal_zone0/temp","r"); long t=0; if(f){ if(fscanf(f,"%ld",&t)!=1) t=0; fclose(f);} return t/1000.0; }
static double freqMHz(){ FILE*f=fopen("/sys/devices/system/cpu/cpu0/cpufreq/scaling_cur_freq","r"); long t=0; if(f){ if(fscanf(f,"%ld",&t)!=1) t=0; fclose(f);} return t/1000.0; }

static const char* SRC = R"CLC(
#ifdef USE_HALF
#pragma OPENCL EXTENSION cl_khr_fp16 : enable
typedef half T; typedef half4 T4;
#else
typedef float T; typedef float4 T4;
#endif
#define TS 16
// tiled SGEMM, C = A*B, N x N row-major, 16x16 tiles in local memory
__kernel void gemm(const int N, __global const T* A, __global const T* B, __global T* C){
  __local T As[TS][TS]; __local T Bs[TS][TS];
  int tx=get_local_id(0), ty=get_local_id(1);
  int col=get_global_id(0), row=get_global_id(1);
  T acc=0;
  for(int t=0;t<N/TS;t++){
    As[ty][tx]=A[row*N+t*TS+tx];
    Bs[ty][tx]=B[(t*TS+ty)*N+col];
    barrier(CLK_LOCAL_MEM_FENCE);
    for(int k=0;k<TS;k++) acc=fma(As[ty][k],Bs[k][tx],acc);
    barrier(CLK_LOCAL_MEM_FENCE);
  }
  C[row*N+col]=acc;
}
// 2x2 register-blocked variant: each work item computes a 2x2 block (4x fewer local loads per FMA)
__kernel void gemm2(const int N, __global const T* A, __global const T* B, __global T* C){
  __local T As[2*TS][TS]; __local T Bs[TS][2*TS];
  int tx=get_local_id(0), ty=get_local_id(1);
  int col=get_global_id(0)*2, row=get_global_id(1)*2;
  T a00=0,a01=0,a10=0,a11=0;
  for(int t=0;t<N/TS;t++){
    As[2*ty][tx]=A[row*N+t*TS+tx]; As[2*ty+1][tx]=A[(row+1)*N+t*TS+tx];
    Bs[ty][2*tx]=B[(t*TS+ty)*N+col]; Bs[ty][2*tx+1]=B[(t*TS+ty)*N+col+1];
    barrier(CLK_LOCAL_MEM_FENCE);
    for(int k=0;k<TS;k++){
      T x0=As[2*ty][k], x1=As[2*ty+1][k], y0=Bs[k][2*tx], y1=Bs[k][2*tx+1];
      a00=fma(x0,y0,a00); a01=fma(x0,y1,a01); a10=fma(x1,y0,a10); a11=fma(x1,y1,a11);
    }
    barrier(CLK_LOCAL_MEM_FENCE);
  }
  C[row*N+col]=a00; C[row*N+col+1]=a01; C[(row+1)*N+col]=a10; C[(row+1)*N+col+1]=a11;
}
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
// separable-free direct KxK convolution on 8-bit gray, clamp-to-edge borders, weights in __constant (fixed point /256 sums done in float)
__kernel void conv(const int W, const int H, const int R, __global const uchar* in, __global uchar* out, __constant float* w){
  int x=get_global_id(0), y=get_global_id(1);
  if(x>=W||y>=H) return;
  float s=0; int K=2*R+1;
  for(int j=-R;j<=R;j++){ int yy=clamp(y+j,0,H-1);
    for(int i=-R;i<=R;i++){ int xx=clamp(x+i,0,W-1); s+=w[(j+R)*K+(i+R)]*in[yy*W+xx]; } }
  out[y*W+x]=convert_uchar_sat_rte(s);
}
// separable Gaussian, two passes (float intermediate), clamp-to-edge
__kernel void sepH(const int W, const int H, const int R, __global const uchar* in, __global float* tmp, __constant float* w){
  int x=get_global_id(0), y=get_global_id(1); if(x>=W||y>=H) return;
  float s=0; for(int i=-R;i<=R;i++) s+=w[i+R]*in[y*W+clamp(x+i,0,W-1)]; tmp[y*W+x]=s; }
__kernel void sepV(const int W, const int H, const int R, __global const float* tmp, __global uchar* out, __constant float* w){
  int x=get_global_id(0), y=get_global_id(1); if(x>=W||y>=H) return;
  float s=0; for(int j=-R;j<=R;j++) s+=w[j+R]*tmp[clamp(y+j,0,H-1)*W+x]; out[y*W+x]=convert_uchar_sat_rte(s); }
)CLC";

struct Ctx { cl_context ctx; cl_command_queue q; cl_device_id dev; };
static cl_program build(Ctx&c,const char*opts){
  cl_int e; cl_program p=clCreateProgramWithSource(c.ctx,1,&SRC,nullptr,&e); CK(e,"prog");
  e=clBuildProgram(p,1,&c.dev,opts,nullptr,nullptr);
  if(e){ size_t n; clGetProgramBuildInfo(p,c.dev,CL_PROGRAM_BUILD_LOG,0,nullptr,&n); std::vector<char> l(n+1); clGetProgramBuildInfo(p,c.dev,CL_PROGRAM_BUILD_LOG,n,l.data(),nullptr); fprintf(stderr,"build log: %s\n",l.data()); exit(1);}
  return p;
}
static double evms(cl_event ev){ cl_ulong a,b; clGetEventProfilingInfo(ev,CL_PROFILING_COMMAND_START,8,&a,nullptr); clGetEventProfilingInfo(ev,CL_PROFILING_COMMAND_END,8,&b,nullptr); return (b-a)*1e-6; }
static double med(std::vector<double> v){ std::sort(v.begin(),v.end()); return v[v.size()/2]; }
// output: RESULT,<test>,<run>,<value>,<unit>,<extra>
static void out(const char*t,int run,double v,const char*u,const char*extra){ printf("RESULT,%s,%d,%.4f,%s,%s\n",t,run,v,u,extra); fflush(stdout); }

// half conversion helpers (IEEE binary16) on host
static uint16_t f2h(float f){ uint32_t x; memcpy(&x,&f,4); uint32_t s=(x>>16)&0x8000; int e=((x>>23)&0xff)-127+15; uint32_t m=x&0x7fffff;
  if(e<=0) return s; if(e>=31) return s|0x7c00; return s|(e<<10)|(m>>13); }
static float h2f(uint16_t h){ uint32_t s=(h&0x8000)<<16; int e=(h>>10)&31; uint32_t m=h&0x3ff; uint32_t x;
  if(e==0){ if(!m) x=s; else { e=1; while(!(m&0x400)){m<<=1;e--;} m&=0x3ff; x=s|((e+127-15)<<23)|(m<<13);} } else if(e==31) x=s|0x7f800000|(m<<13); else x=s|((e+127-15)<<23)|(m<<13);
  float f; memcpy(&f,&x,4); return f; }

int main(int argc,char**argv){
  int runs=3; int N=argc>1?atoi(argv[1]):1024; const char* only=argc>2?argv[2]:"all";
  cl_platform_id pl; cl_int e; CK(clGetPlatformIDs(1,&pl,nullptr),"plat");
  Ctx c; CK(clGetDeviceIDs(pl,CL_DEVICE_TYPE_GPU,1,&c.dev,nullptr),"dev");
  c.ctx=clCreateContext(nullptr,1,&c.dev,nullptr,nullptr,&e); CK(e,"ctx");
  c.q=clCreateCommandQueue(c.ctx,c.dev,CL_QUEUE_PROFILING_ENABLE,&e); CK(e,"q");
  char nm[128]; clGetDeviceInfo(c.dev,CL_DEVICE_NAME,128,nm,nullptr); printf("DEVICE,%s\n",nm);
  char ex[64]; snprintf(ex,64,"temp_start=%.1f",tempC());
  bool all=!strcmp(only,"all");

  if(all||!strcmp(only,"gemm")){
    Eigen::setNbThreads(4);
    size_t n2=(size_t)N*N;
    Eigen::MatrixXf A=Eigen::MatrixXf::Random(N,N), B=Eigen::MatrixXf::Random(N,N), Cc(N,N);
    // row-major copies for the GPU (Eigen default col-major; compute C=A*B on both from the same logical matrices)
    Eigen::Matrix<float,-1,-1,Eigen::RowMajor> Ar=A, Br=B;
    double flop=2.0*N*N*N;
    Cc.noalias()=A*B; // warm
    for(int r=0;r<runs;r++){
      char x[96]; snprintf(x,96,"N=%d;temp_start=%.1f;mhz=%.0f",N,tempC(),freqMHz());
      std::vector<double> t; for(int i=0;i<3;i++){ auto a=Clk::now(); Cc.noalias()=A*B; auto b=Clk::now(); t.push_back(ms(a,b)); }
      double m=med(t); char y[128]; snprintf(y,128,"%s;temp_end=%.1f;mhz_end=%.0f",x,tempC(),freqMHz());
      out("sgemm_cpu_eigen",r+1,flop/m/1e6,"GFLOPS",y);
    }
    Eigen::Matrix<float,-1,-1,Eigen::RowMajor> Cref=Cc;
    for(int half=0;half<2;half++){
      cl_program p=build(c,half?"-DUSE_HALF":"");
      for(int kv=0;kv<3;kv++){
        const char* kn=kv==2?"gemmv":kv?"gemm2":"gemm";
        cl_kernel k=clCreateKernel(p,kn,&e); CK(e,"kern");
        size_t es=half?2:4;
        std::vector<uint16_t> Ah,Bh; std::vector<float> Ao,Bo;
        const void *ap,*bp; if(half){ Ah.resize(n2);Bh.resize(n2); for(size_t i=0;i<n2;i++){Ah[i]=f2h(Ar.data()[i]);Bh[i]=f2h(Br.data()[i]);} ap=Ah.data();bp=Bh.data(); } else { ap=Ar.data();bp=Br.data(); }
        cl_mem dA=clCreateBuffer(c.ctx,CL_MEM_READ_ONLY,n2*es,nullptr,&e),dB=clCreateBuffer(c.ctx,CL_MEM_READ_ONLY,n2*es,nullptr,&e),dC=clCreateBuffer(c.ctx,CL_MEM_WRITE_ONLY,n2*es,nullptr,&e);
        std::vector<uint8_t> hc(n2*es);
        for(int r=0;r<runs;r++){
          double t0=tempC();
          cl_event e1,e2,e3; auto a=Clk::now();
          CK(clEnqueueWriteBuffer(c.q,dA,CL_TRUE,0,n2*es,ap,0,nullptr,&e1),"wA"); CK(clEnqueueWriteBuffer(c.q,dB,CL_TRUE,0,n2*es,bp,0,nullptr,&e2),"wB");
          auto b=Clk::now(); double h2d=ms(a,b);
          int NN=N; clSetKernelArg(k,0,4,&NN); clSetKernelArg(k,1,sizeof(cl_mem),&dA); clSetKernelArg(k,2,sizeof(cl_mem),&dB); clSetKernelArg(k,3,sizeof(cl_mem),&dC);
          size_t dv=kv==2?4:kv?2:1; size_t g[2]={(size_t)(N/dv),(size_t)(N/dv)}, l[2]={16,16};
          std::vector<double> kt; double kmax=0;
          for(int i=0;i<3;i++){ cl_event ev; CK(clEnqueueNDRangeKernel(c.q,k,2,nullptr,g,l,0,nullptr,&ev),"nd"); CK(clWaitForEvents(1,&ev),"wait"); kt.push_back(evms(ev)); }
          auto a2=Clk::now(); CK(clEnqueueReadBuffer(c.q,dC,CL_TRUE,0,n2*es,hc.data(),0,nullptr,&e3),"rC"); auto b2=Clk::now(); double d2h=ms(a2,b2);
          double err=0,rmax=0; for(size_t i=0;i<n2;i++){ float v=half?h2f(((uint16_t*)hc.data())[i]):((float*)hc.data())[i]; err=std::max(err,(double)fabsf(v-Cref.data()[i])); rmax=std::max(rmax,(double)fabsf(Cref.data()[i])); }
          double m=med(kt); char y[200]; snprintf(y,200,"N=%d;kernel=%s;h2d_ms=%.2f;d2h_ms=%.2f;kernel_ms=%.2f;maxabserr=%.3g;maxref=%.3g;temp_start=%.1f;temp_end=%.1f;mhz_end=%.0f",N,kn,h2d,d2h,m,err,rmax,t0,tempC(),freqMHz());
          out(half?"hgemm_gpu":"sgemm_gpu",r+1,flop/m/1e6,"GFLOPS",y);
        }
        clReleaseMemObject(dA);clReleaseMemObject(dB);clReleaseMemObject(dC);clReleaseKernel(k);
      }
      clReleaseProgram(p);
    }
  }

  if(all||!strcmp(only,"conv")){
    int W=1920,H=1080; cv::Mat img(H,W,CV_8UC1); cv::theRNG().state=12345; cv::randu(img,0,256);
    cv::setNumThreads(4);
    cl_program p=build(c,"");
    cl_kernel k=clCreateKernel(p,"conv",&e); CK(e,"conv");
    for(int K=3;K<=5;K+=2){
      int R=K/2; cv::Mat kx=cv::getGaussianKernel(K,0,CV_32F); cv::Mat k2=kx*kx.t();
      cv::Mat ref; 
      cv::filter2D(img,ref,-1,k2,cv::Point(-1,-1),0,cv::BORDER_REPLICATE);
      cl_mem dI=clCreateBuffer(c.ctx,CL_MEM_READ_ONLY,W*H,nullptr,&e),dO=clCreateBuffer(c.ctx,CL_MEM_WRITE_ONLY,W*H,nullptr,&e),dW=clCreateBuffer(c.ctx,CL_MEM_READ_ONLY,K*K*4,nullptr,&e);
      CK(clEnqueueWriteBuffer(c.q,dW,CL_TRUE,0,K*K*4,k2.data,0,nullptr,nullptr),"wW");
      char tn[32];
      for(int r=0;r<runs;r++){
        cv::Mat o; std::vector<double> t; double t0=tempC();
        for(int i=0;i<20;i++){ auto a=Clk::now(); cv::filter2D(img,o,-1,k2,cv::Point(-1,-1),0,cv::BORDER_REPLICATE); auto b=Clk::now(); t.push_back(ms(a,b)); }
        char y[160]; snprintf(y,160,"K=%d;op=filter2D;temp_start=%.1f;temp_end=%.1f;mhz_end=%.0f",K,t0,tempC(),freqMHz());
        snprintf(tn,32,"conv%dx%d_cpu_opencv",K,K); out(tn,r+1,med(t),"ms",y);
        // separable Gaussian (what a user would call blur)
        t.clear(); cv::Mat ob; t0=tempC();
        for(int i=0;i<20;i++){ auto a=Clk::now(); cv::GaussianBlur(img,ob,cv::Size(K,K),0,0,cv::BORDER_REPLICATE); auto b=Clk::now(); t.push_back(ms(a,b)); }
        snprintf(y,160,"K=%d;op=GaussianBlur;temp_start=%.1f;temp_end=%.1f",K,t0,tempC());
        snprintf(tn,32,"blur%dx%d_cpu_opencv",K,K); out(tn,r+1,med(t),"ms",y);
        // GPU
        t0=tempC(); auto a=Clk::now(); CK(clEnqueueWriteBuffer(c.q,dI,CL_TRUE,0,W*H,img.data,0,nullptr,nullptr),"wI"); auto b=Clk::now(); double h2d=ms(a,b);
        clSetKernelArg(k,0,4,&W);clSetKernelArg(k,1,4,&H);clSetKernelArg(k,2,4,&R);clSetKernelArg(k,3,sizeof(cl_mem),&dI);clSetKernelArg(k,4,sizeof(cl_mem),&dO);clSetKernelArg(k,5,sizeof(cl_mem),&dW);
        size_t l[2]={16,16}, g[2]={(size_t)((W+15)/16*16),(size_t)((H+15)/16*16)};
        std::vector<double> kt; for(int i=0;i<20;i++){ cl_event ev; CK(clEnqueueNDRangeKernel(c.q,k,2,nullptr,g,l,0,nullptr,&ev),"nd"); CK(clWaitForEvents(1,&ev),"w"); kt.push_back(evms(ev)); }
        cv::Mat go(H,W,CV_8UC1); a=Clk::now(); CK(clEnqueueReadBuffer(c.q,dO,CL_TRUE,0,W*H,go.data,0,nullptr,nullptr),"rO"); b=Clk::now(); double d2h=ms(a,b);
        cv::Mat diff; cv::absdiff(go,ref,diff); double mx; cv::minMaxLoc(diff,nullptr,&mx);
        snprintf(y,160,"K=%d;h2d_ms=%.2f;d2h_ms=%.2f;maxabserr=%.0f(8bit);temp_start=%.1f;temp_end=%.1f;mhz_end=%.0f",K,h2d,d2h,mx,t0,tempC(),freqMHz());
        snprintf(tn,32,"conv%dx%d_gpu_kernel",K,K); out(tn,r+1,med(kt),"ms",y);
        { cl_kernel kh=clCreateKernel(p,"sepH",&e),kv2=clCreateKernel(p,"sepV",&e); cl_mem dT=clCreateBuffer(c.ctx,CL_MEM_READ_WRITE,(size_t)W*H*4,nullptr,&e),dW1=clCreateBuffer(c.ctx,CL_MEM_READ_ONLY,K*4,nullptr,&e);
          cv::Mat kxx=cv::getGaussianKernel(K,0,CV_32F); CK(clEnqueueWriteBuffer(c.q,dW1,CL_TRUE,0,K*4,kxx.data,0,nullptr,nullptr),"w1");
          clSetKernelArg(kh,0,4,&W);clSetKernelArg(kh,1,4,&H);clSetKernelArg(kh,2,4,&R);clSetKernelArg(kh,3,sizeof(cl_mem),&dI);clSetKernelArg(kh,4,sizeof(cl_mem),&dT);clSetKernelArg(kh,5,sizeof(cl_mem),&dW1);
          clSetKernelArg(kv2,0,4,&W);clSetKernelArg(kv2,1,4,&H);clSetKernelArg(kv2,2,4,&R);clSetKernelArg(kv2,3,sizeof(cl_mem),&dT);clSetKernelArg(kv2,4,sizeof(cl_mem),&dO);clSetKernelArg(kv2,5,sizeof(cl_mem),&dW1);
          std::vector<double> st; for(int i=0;i<20;i++){ cl_event e1,e2; CK(clEnqueueNDRangeKernel(c.q,kh,2,nullptr,g,l,0,nullptr,&e1),"h"); CK(clEnqueueNDRangeKernel(c.q,kv2,2,nullptr,g,l,0,nullptr,&e2),"v"); CK(clWaitForEvents(1,&e2),"w"); st.push_back(evms(e1)+evms(e2)); }
          cv::Mat so(H,W,CV_8UC1); CK(clEnqueueReadBuffer(c.q,dO,CL_TRUE,0,W*H,so.data,0,nullptr,nullptr),"rs"); cv::Mat gb; cv::GaussianBlur(img,gb,cv::Size(K,K),0,0,cv::BORDER_REPLICATE); cv::Mat d2; cv::absdiff(so,gb,d2); double mx2; cv::minMaxLoc(d2,nullptr,&mx2);
          snprintf(y,160,"K=%d;two_pass_float_tmp;maxabserr=%.0f(8bit vs GaussianBlur);temp_end=%.1f",K,mx2,tempC()); snprintf(tn,32,"blur%dx%d_gpu_kernel",K,K); out(tn,r+1,med(st),"ms",y);
          clReleaseMemObject(dT);clReleaseMemObject(dW1);clReleaseKernel(kh);clReleaseKernel(kv2); }

      }
      clReleaseMemObject(dI);clReleaseMemObject(dO);clReleaseMemObject(dW);
    }
  }
  if(all||!strcmp(only,"xfer")){
    for(size_t MB: {4,16}){ size_t n=MB<<20; std::vector<uint8_t> h(n,7),h2(n);
      for(int r=0;r<runs;r++){
        char y[128]; double t0=tempC();
        std::vector<double> a1,a2,a3,a4,a5;
        cl_mem d=clCreateBuffer(c.ctx,CL_MEM_READ_WRITE,n,nullptr,&e); cl_mem dz=clCreateBuffer(c.ctx,CL_MEM_READ_WRITE|CL_MEM_ALLOC_HOST_PTR,n,nullptr,&e); CK(e,"hostptr");
        for(int i=0;i<10;i++){
          auto a=Clk::now(); clEnqueueWriteBuffer(c.q,d,CL_TRUE,0,n,h.data(),0,nullptr,nullptr); auto b=Clk::now(); a1.push_back(ms(a,b));
          a=Clk::now(); clEnqueueReadBuffer(c.q,d,CL_TRUE,0,n,h2.data(),0,nullptr,nullptr); b=Clk::now(); a2.push_back(ms(a,b));
          a=Clk::now(); void*pp=clEnqueueMapBuffer(c.q,dz,CL_TRUE,CL_MAP_WRITE,0,n,0,nullptr,nullptr,&e); memcpy(pp,h.data(),n); clEnqueueUnmapMemObject(c.q,dz,pp,0,nullptr,nullptr); clFinish(c.q); b=Clk::now(); a3.push_back(ms(a,b));
          a=Clk::now(); pp=clEnqueueMapBuffer(c.q,dz,CL_TRUE,CL_MAP_READ,0,n,0,nullptr,nullptr,&e); memcpy(h2.data(),pp,n); clEnqueueUnmapMemObject(c.q,dz,pp,0,nullptr,nullptr); clFinish(c.q); b=Clk::now(); a4.push_back(ms(a,b));
          a=Clk::now(); memcpy(h2.data(),h.data(),n); b=Clk::now(); a5.push_back(ms(a,b));
        }
        char tn[40]; snprintf(y,128,"MB=%zu;temp_start=%.1f;temp_end=%.1f",MB,t0,tempC());
        snprintf(tn,40,"xfer_write_buffer_%zuMB",MB); out(tn,r+1,MB/med(a1)*1000,"MB/s",y);
        snprintf(tn,40,"xfer_read_buffer_%zuMB",MB); out(tn,r+1,MB/med(a2)*1000,"MB/s",y);
        snprintf(tn,40,"xfer_map_write_hostptr_%zuMB",MB); out(tn,r+1,MB/med(a3)*1000,"MB/s",y);
        snprintf(tn,40,"xfer_map_read_hostptr_%zuMB",MB); out(tn,r+1,MB/med(a4)*1000,"MB/s",y);
        snprintf(tn,40,"xfer_host_memcpy_%zuMB",MB); out(tn,r+1,MB/med(a5)*1000,"MB/s",y);
        clReleaseMemObject(d);clReleaseMemObject(dz);
      } }
  }
  return 0;
}
