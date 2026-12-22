<!-- experiment
id: E370
board: BeagleY-AI
date: 2026-12-20
status: works
reached: verified
line: Works on the BeagleY-AI: OpenCL 3.0 on the PowerVR BXS-4-64 peaks at 48.7 GFLOPS (fp16 no faster); on real kernels the four A53 cores win SGEMM 1024 (13.9 against 9.8 GFLOPS, GPU kernels untuned) and 1080p blur, the GPU wins FFT from 2^16 points up (2.3 ms against 38 ms, against one-thread kissfft; level at 2^12); read-back from GPU memory measured 0.10 GB/s and rechecked at 0.05 to 0.11 GB/s across five methods.
stop: none
page: none
-->
# How fast is the BeagleY-AI's (AM67A) PowerVR BXS-4-64 GPU at compute, against its four Cortex-A53 cores?

The GPU peaks near 48.7 GFLOPS, but a plain OpenCL matrix multiply reaches 9.8 and loses to the four A53 cores (13.9 GFLOPS); the cores also win 1080p blur; the GPU wins large FFTs (2.3 ms against 38 ms at 65,536 points, against a one-thread CPU baseline).

Status: Works for OpenCL (2026-12-20). The expectation below was written before the first run. Terms: [vocab](../vocab.md) (OpenCL, GFLOPS, SGEMM). 1 kB = 1,024 bytes.

The board has a PowerVR BXS-4-64 GPU. [TI's AM67A product page](https://www.ti.com/product/AM67A) lists it at 50 GFLOPS with OpenGL ES 3.2 and Vulkan 1.2. `clinfo` shows OpenCL 3.0 with 1 compute unit at 800 MHz and `cl_khr_fp16`. The repo had no GPU compute number for it before this run.

## Expectation (written before any run)

- CPU: Eigen 3.4.0 SGEMM on four A53 cores (NEON, OpenMP) lands near 8 to 14 GFLOPS at 1024 x 1024. The A53 can issue one 128-bit FMA per cycle, so the 1.4 GHz peak is about 45 GFLOPS, and memory-bound code reaches a fraction of it.
- GPU: a plain tiled OpenCL SGEMM (no vendor tuning) reaches 5 to 15 GFLOPS, below the 50 GFLOPS datasheet peak. FP16 (half) is 1.3x to 2x the FP32 number if the hardware has packed half math.
- Convolution on 1080p: the GPU kernel is bandwidth-bound; it matches or beats OpenCV on the A53 for 5x5 once transfers are left out, and loses once the host-to-GPU copy is added.
- Transfers: the GPU shares DDR with the CPU, so a buffer copy costs about one memcpy (1 to 3 GB/s) unless a zero-copy mapping is used.
- Thermal: the bare chip heats under load; each run is kept to a few seconds and the board cools below 60 C between runs.
- Correctness: max absolute error against the CPU result below 1e-3 relative for FP32 and 1e-1 relative for FP16.

## What was run

`beagley-ai/gpu-compute/` (source, `run.sh`, raw logs, README). BeagleBoard Edge AI image 11.00.00.08, Linux 6.12.33, gcc 13.3.0. OpenCL 3.0 on the BXS-4-64 through `libopencl-rogue` 24.2.6643903. CPU side: Eigen 3.4.0 (SGEMM, kissfft), OpenCV 4.9.0 (filter2D, GaussianBlur). GPU FFT: VkFFT 1.3.4 with its OpenCL backend. GPU GEMM and filter kernels are written in this folder, not tuned by a vendor. 3 runs per number except the `clpeak` peaks, which are one pass; each run is the median of 3 to 20 timed repeats; the board stayed at 50 to 53 C with no throttling. To repeat it: `scp -r beagley-ai/gpu-compute beagley:frl-gpu`, then `ssh beagley 'cd ~/frl-gpu && ./run.sh 1024'`; it prints `RESULT,<test>,<run>,<value>,<unit>,<details>` lines (the `omp/` workaround below is needed first). Full table: [the folder README](../../beagley-ai/gpu-compute/README.md); rows in `data/results/beagley-ai.csv`.

## Results against the expectation

| Expected | Measured | Verdict |
|---|---|---|
| CPU SGEMM 8 to 14 GFLOPS | 13.9 | Inside, at the top |
| GPU SGEMM 5 to 15 GFLOPS | 2.8 (tiled) to 9.8 (4x4 vec4) | Inside for the best kernel; the first kernel was below |
| fp16 1.3x to 2x fp32 | 1.05x (8.99 vs 8.56); 0.39x for the vec4 kernel | Wrong. The `clpeak` run shows fp16 and fp32 peaks equal (49.0 vs 48.7), so the GPU has no double-rate half math |
| 5x5 GPU matches or beats OpenCV without transfers | direct 87.6 ms vs filter2D 58.6 ms; separable 41.2 ms vs GaussianBlur 4.0 ms | Wrong. The A53 NEON blur is 10x faster than this GPU kernel |
| Transfers cost about one memcpy | write 1.0 to 1.2 GB/s as expected; read back 0.10 GB/s | Write right. Read back 0.10 GB/s is 10x to 30x below the 1 to 3 GB/s expected and 13x below a plain memcpy (1.33 GB/s). Rechecked with five methods (0.05 to 0.11 GB/s), same result |
| Error below 1e-3 (fp32), 1e-1 (fp16) relative | fp32 7e-5 absolute on values to 50; fp16 0.045; FFT 3e-5 relative to the largest value | Inside |

The result that changes a design decision: the datasheet's 50 GFLOPS is real (clpeak 48.7) but a matrix multiply written without the vendor's help reaches a fifth of it, so the 4 A53 cores beat the GPU on GEMM and on 1080p filters. The GPU wins where the work is large and regular: the 2^16-point FFT takes 2.3 ms against 38 ms, and with both copies added (1.5 ms in, 4.9 ms out) it is still 8.7 ms in total. At 2^20 points it is 40 ms against 1,323 ms; at 2^12 the CPU is level (0.515 ms against 0.545 ms). The CPU side is one thread of kissfft, a weak baseline.

## What broke and the fix

Each item is also an entry in the [BeagleY-AI FAQ](../../beagley-ai/FAQ.md) (GPU compute section).

- **No `omp.h`, and `-fopenmp` failed with `cannot read spec file 'libgomp.spec'`.** The image has `libgomp.so.1` but no dev files and no `libgomp-dev` package. Fix: put `omp.h` from gcc 12 in a folder `omp/` (the run copied it from a gcc 12 container layer on the board; on a machine with Docker, `docker run --rm -v "$PWD/omp:/o" gcc:12 sh -c 'cp "$(gcc -print-file-name=include)/omp.h" /o/'` gives the same header, a command not run here), write `omp/libgomp.spec` as the one line `*link_gomp: -l:libgomp.so.1`, then compile with `-B omp -I omp`. Without OpenMP, Eigen's GEMM runs on one core. Cause: Setup or handling.
- **`cannot find -lOpenCL`.** Only `libOpenCL.so.1` is installed. Link with `-l:libOpenCL.so.1`. Cause: Setup or handling.
- **The fp16 4x4 vec4 kernel returned garbage (max abs error 50.1, equal to the largest value) with `vload4`/`vstore4` on `half`.** Replacing them with a pointer cast to `half4` gave the right answer (error 0.045). Cause not isolated; it looks like a driver or compiler fault on `vload4` for half. Cause: Third-party behavior (suspected). The first-pass log is `beagley-ai/gpu-compute/logs/first-pass-half-gemmv-bug.log`.
- **The FFT benchmark takes about 5 minutes to compile on the board** (VkFFT); start it in the background. Cause: Setup or handling.
- **`opkg` has no OpenBLAS.** Eigen's own GEMM is the CPU reference instead. Cause: Setup or handling.

## Left open

The read-back recheck (2026-12-20, `bench_readback.cpp`, 3 runs, bytes checked after a GPU write) gave `clEnqueueReadBuffer` 100 MB/s, map plus memcpy 106, `CL_MEM_ALLOC_HOST_PTR` 106, `CL_MEM_USE_HOST_PTR` 94 and NEON loads 47, against 1,226 for plain memcpy. Mapping takes 0.2 ms, so the cost is probably the CPU reading the mapped memory. Cause: Unknown (suspected: Chip limit, an uncached mapping, not confirmed); the cached-allocation flag was not tried.

Not run: Vulkan compute, an FFTW baseline, the power draw of each run.

**Next experiment:** a tuned GPU kernel (a vendor sample or CLBlast, if it is packaged), to see how much of the 48.7 GFLOPS a matrix multiply can reach. Method, source and raw logs: [`beagley-ai/gpu-compute/`](../../beagley-ai/gpu-compute/README.md).
