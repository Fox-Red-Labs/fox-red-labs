# How fast is the BeagleY-AI's GPU at compute, against its four Cortex-A53 cores?

The PowerVR BXS-4-64 reaches 48.7 GFLOPS on clpeak's multiply-add loop (fp32; fp16 is the same), but a plain OpenCL matrix multiply gets 9.8 GFLOPS of it, below the four A53 cores running Eigen at 13.9 GFLOPS. The GPU wins on FFT (2.3 ms against 38 ms at 65,536 points, against a one-thread baseline) and loses on 1080p blurs and filters. Reading a result back from the GPU runs at about 0.1 GB/s.

Terms: [vocab](../../docs/vocab.md). 1 MB = 10^6 bytes in the transfer rows; GFLOPS count 2 N^3 operations for GEMM and 5 N log2 N for FFT. Run page with the expectation written first: [docs/experiments/2026-12-20-beagley-ai-gpu-compute.md](../../docs/experiments/2026-12-20-beagley-ai-gpu-compute.md). Written 2026-12-20.

## Run it

On the board (Arago image, packages from `opkg`: `libeigen-dev`, `libopencv-core-dev`, `libopencv-imgproc-dev`, `libopencl-rogue`, `clpeak`):

```bash
scp -r beagley-ai/gpu-compute beagley:frl-gpu
ssh beagley 'cd ~/frl-gpu && ./run.sh 1024'
```

`run.sh` compiles `bench_cl.cpp` (SGEMM fp32 and fp16, 3x3 and 5x5 blur on a 1080p gray frame, buffer transfers), waits for the board to cool to 55 C, and prints `RESULT,<test>,<run>,<value>,<unit>,<details>` lines. `bench_fft.cpp` (VkFFT, about 5 minutes to compile on the board) is built with the command in `run.sh`. `make_rows.py` turns the logs into `data/results/beagley-ai.csv` rows.

Two things the image lacks, both worked around in this folder: no Khronos OpenCL headers (`cl-headers/`, v2024.10.24; `fetch_deps.sh` clones them and VkFFT 1.3.4 into this folder, neither is kept in the repo) and no `omp.h` with the `libgomp.spec` that `-fopenmp` needs (`omp/`; the header is copied from a gcc 12 container layer on the board, the library is the image's own `libgomp.so.1`).

## What was measured

All rows: median of 3 runs (each run is itself a median of 3 or more timed repeats), board at 50 to 53 C, no throttling seen. Kernel time comes from OpenCL event profiling and leaves out transfers.

| What | Number | Conditions | Level | Source |
|---|---|---|---|---|
| SGEMM 1024x1024, 4 x A53, Eigen 3.4.0 | 13.9 GFLOPS (13.8 to 14.1) | OpenMP 4 threads, NEON | measured | `data/results/beagley-ai.csv` `gpu_compute_gflops` |
| SGEMM, GPU, tiled 16x16 | 2.84 GFLOPS | max abs error 7.4e-5 (largest value 50.1) | measured | same |
| SGEMM, GPU, 2x2 per work item | 8.56 GFLOPS | same error | measured | same |
| SGEMM, GPU, 4x4 per work item, vec4, no local memory | 9.82 GFLOPS (9.60 to 9.83) | same error | measured | same |
| HGEMM (fp16), GPU, 2x2 | 8.99 GFLOPS | max abs error 0.045 | measured | same |
| HGEMM (fp16), GPU, 4x4 vec4 | 3.86 GFLOPS | max abs error 0.045 | measured | same |
| GPU peak, clpeak fp32 float2 / fp16 half2 | 48.7 / 49.0 GFLOPS | one pass | measured | `logs/clpeak.log` |
| 1080p 3x3: OpenCV filter2D / GaussianBlur / GPU direct / GPU separable | 24.1 / 2.41 / 32.6 / 26.6 ms | 8-bit gray, errors 0 / 1 gray level vs the CPU | measured | `gpu_compute_ms` rows |
| 1080p 5x5: OpenCV filter2D / GaussianBlur / GPU direct / GPU separable | 58.6 / 4.03 / 87.6 / 41.2 ms | same | measured | same |
| 1080p frame to the GPU / back | 2.3 ms / 34 to 35 ms | 2.07 MB, blocking | measured | same |
| 1D FFT 2^12: kissfft 1 thread / VkFFT OpenCL | 0.515 / 0.545 ms | error 2e-3 (largest value 68) | measured | same |
| 1D FFT 2^16 | 38.2 / 2.33 ms | error 0.010 (353) | measured | same |
| 1D FFT 2^20 | 1,323 / 40.2 ms | error 0.047 (1,570) | measured | same |
| `clEnqueueWriteBuffer` 16 MB / `clEnqueueReadBuffer` 16 MB | 1,182 / 104 MB/s | plain `memcpy` in ordinary memory 1,326 MB/s | measured | `gpu_transfer_mbs` rows |

## Not proven

- The GPU kernels are plain and untuned. 9.8 of 48.7 GFLOPS says the kernels, not the chip, set the matrix-multiply number. The OpenCL local memory is 4 KiB.
- The FFT CPU side is Eigen's kissfft on one thread, a weak baseline. FFTW or a NEON FFT library was not on the image. Read the FFT ratio as a floor on what a tuned CPU FFT would beat.
- The fast read-back path was not found. Rechecked 2026-12-20 (`bench_readback.cpp`, data checked after a GPU write, 3 runs): `clEnqueueReadBuffer` 100, map plus memcpy 106, `CL_MEM_ALLOC_HOST_PTR` 106, `CL_MEM_USE_HOST_PTR` 94, NEON loads 47 MB/s. Mapping takes 0.2 ms, so the CPU read of the mapped memory is the cost (likely an uncached mapping; not confirmed). `cl_img_cached_allocations` was not tried.
- Vulkan compute, the GPU's power draw and sustained load beyond a few seconds were not measured. The C7x was left out on purpose.
- fp16 on the CPU: the A53 has no half-precision arithmetic (`/proc/cpuinfo` lists no `asimdhp`), so there is no CPU fp16 row.

## Where these facts come from

BeagleY-AI 4 GB, Edge AI image 11.00.00.08 (Arago 2025.01), Linux 6.12.33, gcc 13.3.0, 2026-12-20. Packages (opkg): libeigen-dev 3.4.0-r0.7, libopencv-core409 and imgproc409 4.9.0-r0.51, libopencl-rogue 24.2.6643903-r4.2, opencl-icd-loader 2023.12.14-r0.7, clpeak 1.1.4-r0.2, libgomp1 13.3.0-r0.21. VkFFT 1.3.4 (MIT, `vkfft/`). Device: `PowerVR B-Series BXS-4-64`, OpenCL 3.0, 1 compute unit at 800 MHz, `cl_khr_fp16`. Data: `data/results/beagley-ai.csv` (tests `gpu_compute_gflops`, `gpu_compute_ms`, `gpu_transfer_mbs`), raw output in `logs/`; `logs/first-pass-half-gemmv-bug.log` holds the first pass, whose fp16 4x4 row was wrong (see the run page).

## Tuned (2026-12-21)

Expected before the runs: pinning the GPU clock to its top step lifts the old kernels (55 percent odds the governor was the main loss); `gemm8x4` at the pinned clock reaches 14 to 22 GFLOPS and passes the A53 cores' 13.9 (65 percent odds); `gemm8x8` wins over 8x4 (40 percent odds); N=2048 is 10 to 25 percent above N=1024; the 5x5 blur stays slower than the CPU (70 percent odds); no GPU hang (90 percent).

What the runs showed:

- **There is no GPU clock to pin.** `/sys/class/devfreq/` is empty on this image (`logs/tuned/gpu-clock-probe.txt`). The `mhz_end` in the E370 logs is `scaling_cur_freq` of A53 core 0 (`bench_cl.cpp`, `freqMHz()`), which the ondemand governor drops to 200 to 400 MHz while the CPU waits for a GPU kernel. It says nothing about the GPU clock, so the "clock moved during the kernels" reading in E370 was the Arm cores' clock. Whether the GPU clock moves is unknown.
- **Work-group size matters more than the clock reading did.** The same `gemmv` kernel ran at 6.5 GFLOPS with the driver's own work-group choice and 9.7 with 16x16 or 16x8 (`logs/tuned/nulllocal/`, `local-size-sweep-1024.log`).
- Kernels (`bench_tuned.cl`, `bench_tuned.cpp`; errors under 2e-4 against Eigen in every run, no GPU errors in dmesg):

| Kernel (work-group 16x8) | N=512 | N=1024 | N=2048 |
|---|---|---|---|
| `gemmv` 4x4 (E370 control) | 9.77 | 9.74 | 9.58 |
| `gemm8x4` | 10.97 | 11.33 | 11.13 |
| `gemm8x8` | 6.76 | 6.85 | 6.90 |

The 8x4 block is 15 percent above the old best at 1024 (11.3 against 9.8 GFLOPS) and does not pass the four A53 cores (14.8 GFLOPS with Eigen in the same session; E370 row 13.9): the 14 to 22 prediction was wrong. The 8x8 block loses 30 percent (register pressure), so the 40 percent odds went the wrong way. N=2048 is 2 percent below N=1024, not 10 to 25 percent above. The 5x5 blur reran unchanged: GPU direct 87.6 ms and separable 41.2 ms against 58.6 and 4.0 on the CPU (OpenCV). No hang. The pinned-clock cases are `not_supported`.
