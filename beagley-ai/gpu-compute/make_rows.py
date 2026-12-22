#!/usr/bin/env python3
"""Turn logs/*.log into rows for data/results/beagley-ai.csv (median in value, max in value_hi, min and max in the note).
Usage: python3 make_rows.py >> ../../data/results/beagley-ai.csv"""
import csv, collections, statistics, sys, os
here = os.path.dirname(os.path.abspath(__file__))
COND = ("BeagleY-AI 4 GB (AM67A), Edge AI image 11.00.00.08, Linux 6.12.33; PowerVR BXS-4-64 via OpenCL 3.0 (libopencl-rogue 24.2.6643903), "
        "4x Cortex-A53 cpufreq ondemand (1.4 GHz under load); no fan or heatsink; board 50 to 53 C during runs, no throttling seen; "
        "3 runs after cooling to 55 C or less")
SRC = "beagley-ai/gpu-compute/README.md"
g = collections.defaultdict(list)
for f in ("gemm-conv-xfer.log", "fft.log"):
    for l in open(os.path.join(here, "logs", f)):
        if l.startswith("RESULT"):
            _, t, run, v, u, ex = l.strip().split(",", 5)
            kv = dict(p.split("=", 1) for p in ex.split(";") if "=" in p)
            g[t, kv.get("N") or kv.get("K") or kv.get("MB"), kv.get("kernel", "")].append((float(v), kv))
w = csv.writer(sys.stdout, lineterminator="\n")
def row(test, variant, vals, note, cond=COND, source=SRC, checked="host-clock"):
    vals = sorted(vals); med = statistics.median(vals)
    w.writerow(["beagley-ai", test, variant, "measured", f"{med:.4g}", f"{vals[-1]:.4g}", len(vals), "", cond, "2026-12-20", source, checked,
                f"{note}; runs span {vals[0]:.4g} to {vals[-1]:.4g}"])
def vs(k): return [a for a, _ in g[k]]
def kvs(k, f): return [float(b[f]) for _, b in g[k] if f in b]
def err(k, f="maxabserr"): return ",".join(sorted(set(b[f] for _, b in g[k])))
EXT = "ran against Eigen 3.4.0 on the same matrices"
# SGEMM, N=1024
row("gpu_compute_gflops", "cpu-a53x4-eigen-fp32-gemm-1024", vs(("sgemm_cpu_eigen", "1024", "")), "Eigen 3.4.0 (OpenMP 4 threads, NEON), C=A*B 1024x1024; reference for the GPU error check")
for k, nm in (("gemm", "tiled16"), ("gemm2", "tiled16-2x2"), ("gemmv", "nolocal-4x4-vec4")):
    kk = ("sgemm_gpu", "1024", k)
    row("gpu_compute_gflops", f"gpu-opencl-fp32-{nm}-gemm-1024", vs(kk), f"own OpenCL kernel, kernel time from event profiling; max abs error vs Eigen {err(kk)} (largest value {err(kk,'maxref')})", checked="by-us")
    kk = ("hgemm_gpu", "1024", k)
    row("gpu_compute_gflops", f"gpu-opencl-fp16-{nm}-gemm-1024", vs(kk), f"cl_khr_fp16 half in and out; max abs error vs Eigen fp32 {err(kk)} (largest value {err(kk,'maxref')})", checked="by-us")
w.writerow(["beagley-ai", "gpu_compute_gflops", "cpu-a53x4-fp16-gemm-1024", "not_applicable", "", "", "", "", "Cortex-A53 is Armv8.0: /proc/cpuinfo lists no asimdhp", "2026-12-20", SRC, "self-report", "the A53 has no FP16 arithmetic block, so there is no CPU half-precision GEMM to compare"])
# image filters, 1080p gray
for K in ("3", "5"):
    row("gpu_compute_ms", f"cpu-a53x4-opencv-filter2d-{K}x{K}-1080p", vs((f"conv{K}x{K}_cpu_opencv", K, "")), "OpenCV 4.9.0 filter2D, 8-bit gray 1920x1080, Gaussian weights, 4 threads, BORDER_REPLICATE")
    row("gpu_compute_ms", f"cpu-a53x4-opencv-gaussianblur-{K}x{K}-1080p", vs((f"blur{K}x{K}_cpu_opencv", K, "")), "OpenCV 4.9.0 GaussianBlur (separable, fixed point), 8-bit gray 1080p, 4 threads")
    kk = (f"conv{K}x{K}_gpu_kernel", K, "")
    row("gpu_compute_ms", f"gpu-opencl-direct-{K}x{K}-1080p", vs(kk), f"own OpenCL direct {K}x{K} kernel, 1 pixel per work item, global-memory reads; max abs error vs filter2D {err(kk)} gray levels (0 = identical)", checked="by-us")
    kk = (f"blur{K}x{K}_gpu_kernel", K, "")
    row("gpu_compute_ms", f"gpu-opencl-separable-{K}x{K}-1080p", vs(kk), f"own OpenCL two-pass separable kernels (float intermediate); max abs error vs GaussianBlur {err(kk)} gray level", checked="by-us")
    kk = (f"conv{K}x{K}_gpu_kernel", K, "")
    row("gpu_compute_ms", f"gpu-opencl-1080p-copy-to-device-{K}x{K}", kvs(kk, "h2d_ms"), "one 1920x1080 8-bit frame (2.07 MB) clEnqueueWriteBuffer, blocking, one per run")
    row("gpu_compute_ms", f"gpu-opencl-1080p-copy-from-device-{K}x{K}", kvs(kk, "d2h_ms"), "one 1920x1080 8-bit frame clEnqueueReadBuffer, blocking, one per run; read-back is the slow direction (see gpu_transfer_mbs)")
# FFT
for lg in ("2^12", "2^16", "2^20"):
    kk = ("fft_cpu_eigen_kissfft", lg, "")
    row("gpu_compute_ms", f"cpu-a53-eigen-kissfft-fft-{lg.replace('^','e')}", vs(kk), f"Eigen unsupported FFT module (kissfft), ONE thread, complex fp32, N={lg}; a weak baseline, FFTW and NEON FFT libraries were not on the image")
    kk = ("fft_gpu_vkfft_opencl", lg, "")
    row("gpu_compute_ms", f"gpu-vkfft-1.3.4-opencl-fft-{lg.replace('^','e')}", vs(kk), f"VkFFT 1.3.4 OpenCL backend, complex fp32 forward, N={lg}; max abs error vs kissfft {err(kk)} (largest value {err(kk,'maxref')}); to-device copy {statistics.median(kvs(kk,'h2d_ms')):.3g} ms, from-device copy {statistics.median(kvs(kk,'d2h_ms')):.3g} ms", checked="by-us")
# transfers
for MB in ("4", "16"):
    for nm, d in (("write-buffer", "clEnqueueWriteBuffer"), ("read-buffer", "clEnqueueReadBuffer"), ("map-write-hostptr", "map and memcpy into CL_MEM_ALLOC_HOST_PTR buffer"), ("map-read-hostptr", "map and memcpy out of CL_MEM_ALLOC_HOST_PTR buffer"), ("host-memcpy", "plain memcpy in ordinary memory, for scale")):
        row("gpu_transfer_mbs", f"{nm}-{MB}mb", vs((f"xfer_{nm.replace('-','_')}_{MB}MB", MB, "")), d)
# clpeak
CP = "clpeak 1.1.4, its own timing, one pass"
for v, val, hi, n in (("fp32-float2", 48.74, 48.74, "single-precision compute peak, float2 vector"), ("fp16-half2", 48.97, 48.97, "half-precision compute peak, half2 vector (same as fp32: no double rate)"), ("fp32-scalar", 25.36, 25.36, "scalar float peak")):
    w.writerow(["beagley-ai", "gpu_compute_gflops", f"gpu-opencl-clpeak-{v}", "measured", val, "", 1, "", COND, "2026-12-20", "beagley-ai/gpu-compute/logs/clpeak.log", "self-report", n + "; " + CP])
w.writerow(["beagley-ai", "mem_bandwidth", "gpu-opencl-clpeak-global-float4", "measured", 8040, "", 1, "", COND, "2026-12-20", "beagley-ai/gpu-compute/logs/clpeak.log", "self-report", "clpeak global memory bandwidth, float4 reads, 8.04 GB/s (float 1.56, float2 3.09, float8 3.96, float16 5.45); one pass"])
