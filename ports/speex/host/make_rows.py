#!/usr/bin/env python3
"""Write RESULTS-ROWS.csv from the kept logs: make_rows.py   (run from anywhere; reads ../logs)"""
import csv, pathlib, re
L = pathlib.Path(__file__).resolve().parent.parent / "logs"
def rows(p):
    o = {}
    for l in open(p):
        if l.startswith("ROW "):
            d = dict(kv.split("=", 1) for kv in l[4:].split())
            if d["name"] not in o or "snr" not in o[d["name"]]:
                o[d["name"]] = d
    return o
fx, fl = rows(L / "host-run1.txt"), rows(L / "float-run1.txt")
clk = [float(re.search(r"error_percent=(\S+)", open(L / f"host-run{i}.txt").read()).group(1)) for i in (1, 2, 3)]
V = "speex-1.2.1-ticlang-o2"
COND = ("ports/speex/build.sh, TI Arm Clang 5.1.1 -O2, AM13E2x SDK 26.01.00.03, Speex 1.2.1 (BSD), 200 MHz, code from flash, no RTOS, UART 2 Mbaud, "
        "%s, 20 ms frames, cycles from the core's DWT counter on the chip, speech clip of 200 frames (proof) or its first 40 frames (grid)")
OUT = []
def add(test, variant, value, runs, cond, src, checked, note, value_hi=""):
    OUT.append(["am13e230", test, variant, "measured", value, value_hi, runs, 200, cond, "2026-12-05", src, checked, note])
fixed, flt = COND % "fixed point", COND % "single-precision floating point"
add("port_flash_bytes", V + "-fixed", 125448, 1, fixed, "ports/speex/logs/size.txt", "linker", "main flash used: codec, codebook tables, KISS FFT, C library, SDK start-up")
add("port_flash_bytes", V + "-float", 129640, 1, flt, "ports/speex/logs/size.txt", "linker", "same code with the floating-point library and smallft")
add("port_ram_bytes", V + "-fixed", 94186, 1, fixed, "ports/speex/logs/size.txt", "linker", "reserved by the image: 65536 B heap in the 96 kB data RAM plus 28650 B in the 32 kB code-bus RAM (24576 B stack); the codec needs about 16 kB of it (4010 B static, 7624 B stack peak, 4424 B wideband states)")
add("speex_stack_peak_bytes", V + "-fixed", 7624, 3, fixed, "ports/speex/logs/host-run3.txt", "serial", "stack high-water mark over every setting tried (painted stack, read back), wideband quality 7 complexity 10 the worst")
add("speex_stack_peak_bytes", V + "-float", 14592, 1, flt, "ports/speex/logs/float-run1.txt", "serial", "stack high-water mark over every setting tried")
add("speex_encoder_state_bytes", V + "-fixed-narrowband", 1780, 3, fixed, "ports/speex/logs/host-run3.txt", "serial", "bytes allocated by speex_encoder_init, counted by the allocator hook; scratch space is on the stack (VAR_ARRAYS)")
add("speex_decoder_state_bytes", V + "-fixed-narrowband", 1548, 3, fixed, "ports/speex/logs/host-run3.txt", "serial", "bytes allocated by speex_decoder_init")
add("speex_encoder_state_bytes", V + "-fixed-wideband", 2320, 3, fixed, "ports/speex/logs/host-run3.txt", "serial", "bytes allocated by speex_encoder_init, wideband (16 kHz)")
add("speex_decoder_state_bytes", V + "-fixed-wideband", 2104, 3, fixed, "ports/speex/logs/host-run3.txt", "serial", "bytes allocated by speex_decoder_init, wideband (16 kHz)")
add("port_repl_checks", V + "-fixed-host-checks", 240, 3, fixed, "ports/speex/logs/host-run3.txt", "serial", "240 of 240 codec checks in each of 3 runs: 110 settings (10 also over the whole clip), packets equal the Mac build and decoded samples equal the Mac build (6,400 frames each way per run); the clock check is a separate row")
add("port_lines_changed", V, 0, 1, fixed, "ports/speex/README.md", "by-us", "lines changed in upstream; the types header Speex generates at configure time is written by hand outside the library copy")
add("speex_packets_equal_mac", V + "-fixed", 6400, 3, fixed, "ports/speex/logs/host-run3.txt", "serial", "of 6,400 frames in each run: encoded packet from the chip equals the Mac fixed-point build's, 110 settings")
add("speex_samples_equal_mac", V + "-fixed", 6400, 3, fixed, "ports/speex/logs/host-run3.txt", "serial", "of 6,400 frames in each run: every decoded sample from the chip equals the Mac build's")
for n in ("nb-q2-c3", "nb-q5-c3", "nb-q8-c3", "nb-q10-c3", "wb-q3-c3", "wb-q6-c3", "wb-q9-c3"):
    r = fx[n]; band = "narrowband (8 kHz)" if n.startswith("nb") else "wideband (16 kHz)"
    add("speex_bitrate_kbps", V + "-" + n, r["kbps"], 1, fixed, "ports/speex/logs/host-run3.txt", "serial", band + ", constant bit rate, whole clip")
    add("speex_segsnr_db", V + "-" + n, r["snr"], 1, fixed, "ports/speex/logs/host-run3.txt", "host-clock", "segmental SNR of decoded audio against the input, computed on the Mac (frames clamped to -10 and 35 dB, best delay %s samples)" % r["delay"])
for n in ("nb-q0-c3", "nb-q2-c3", "nb-q5-c3", "nb-q8-c3", "nb-q10-c3", "nb-q3-c1", "nb-q5-c1", "nb-q5-c10", "wb-q3-c1", "wb-q3-c3", "wb-q6-c3", "wb-q9-c3"):
    r = fx[n]; f = fl.get(n)
    add("speex_encode_cycles", V + "-fixed-" + n, int(round(float(r["ecyc"]))), 3, fixed, "ports/speex/logs/host-run3.txt", "serial", "mean cycles per 20 ms frame (worst frame %s)" % r["emax"])
    add("speex_encode_pct_rt", V + "-fixed-" + n, r["enc_pct"], 3, fixed, "ports/speex/logs/host-run3.txt", "serial", "percent of real time: cycles per frame over 4,000,000 (20 ms at 200 MHz); identical in 3 runs")
    add("speex_decode_pct_rt", V + "-fixed-" + n, r["dec_pct"], 3, fixed, "ports/speex/logs/host-run3.txt", "serial", "decoder with enhancer on; %s cycles per frame" % int(round(float(r["dcyc"]))))
    if f:
        add("speex_encode_pct_rt", V + "-float-" + n, f["enc_pct"], 1, flt, "ports/speex/logs/float-run1.txt", "serial", "same setting on the single-precision FPU build")
        add("speex_decode_pct_rt", V + "-float-" + n, f["dec_pct"], 1, flt, "ports/speex/logs/float-run1.txt", "serial", "same setting on the single-precision FPU build")
add("clock_error_percent", V, clk[2], 3, fixed, "ports/speex/logs/host-run3.txt", "host-clock", "cycle counter against the host clock over 15 s in three runs: %s, %s and %s percent; the third is outside 0.1 percent and was not traced" % tuple(clk), value_hi=clk[0])
with open(L.parent / "RESULTS-ROWS.csv", "w", newline="") as f:
    w = csv.writer(f)
    w.writerow("board,test,variant,status,value,value_hi,runs,clock_mhz,conditions,date,source,checked,note".split(","))
    w.writerows(OUT)
print(len(OUT), "rows")
