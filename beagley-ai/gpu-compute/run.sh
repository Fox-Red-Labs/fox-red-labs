#!/bin/bash
# Run on the BeagleY-AI: build, then run each test group (3 runs each, cooled to 55 C first). Usage: ./run.sh [N]
# Needs: g++, libeigen-dev, libopencv-core-dev, libopencv-imgproc-dev, libopencl-rogue (all opkg), Khronos CL headers in ./cl-headers,
# and ./omp/omp.h + ./omp/libgomp.spec (see README: the image has libgomp.so.1 but no omp.h).
set -e
cd "$(dirname "$0")"
N=${1:-1024}
[ -x bench_cl ] || g++ -O3 -mcpu=cortex-a53 -fopenmp -B omp -I omp -I cl-headers -I /usr/include/eigen3 -I /usr/include/opencv4 \
  bench_cl.cpp -o bench_cl -l:libOpenCL.so.1 -lopencv_core -lopencv_imgproc
cool(){ while [ "$(cat /sys/class/thermal/thermal_zone0/temp)" -gt 55000 ]; do sleep 5; done; }
for t in gemm conv xfer; do cool; ./bench_cl "$N" "$t"; done
# FFT needs VkFFT 1.3.4 (MIT, in ./vkfft) and takes about 5 minutes to compile on the board:
#   g++ -O3 -mcpu=cortex-a53 -I vkfft -I omp -I cl-headers -I /usr/include/eigen3 bench_fft.cpp -o bench_fft -l:libOpenCL.so.1
[ -x bench_fft ] && { cool; ./bench_fft; }
