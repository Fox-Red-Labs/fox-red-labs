#!/usr/bin/env python3
"""Turns the logs in ports/jpegdec/logs into RESULTS-ROWS.csv.   python3 ports/jpegdec/host/rows.py > ports/jpegdec/RESULTS-ROWS.csv"""
import csv, json, os, re, statistics, sys
L = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "logs")
S = [json.load(open(os.path.join(L, "run%d-summary.json" % n))) for n in (1, 2, 3)]
size = dict(re.findall(r"(\w+)=(\d+)", open(os.path.join(L, "size.txt")).readline() if False else [l for l in open(os.path.join(L, "size.txt")) if l.startswith("mspm0l2228")][0]))
PIL = json.load(open(os.path.join(L, "pillow-check.json")))
VAR = "jpegdec-1.8.5-ticlang-o2"
COND = ("JPEGDEC 1.8.5 (ff585f2) unmodified, C++ class compiled with TI Arm Clang 5.1.1 -O2 -fno-exceptions -fno-rtti, MSPM0 SDK 2.11.00.07 DriverLib no RTOS, SYSOSC 32 MHz, "
        "images in flash, draw callback keeps nothing; probe <probe serial>; image flashed fresh before each of 3 runs; timed on the chip with the 32 MHz SysTick (1 ms interrupt left running)")
W = csv.writer(sys.stdout, lineterminator="\n")
W.writerow("board,test,variant,status,value,value_hi,runs,clock_mhz,conditions,date,source,checked,note".split(","))
def row(test, val, runs, src, checked, note, hi="", var=VAR, status="measured"):
    W.writerow(["mspm0l2228", test, var, status, val, hi, runs, 32, COND, "2026-12-05", src, checked, note])
fl, ru = int(size["flash_used"]), int(size["ram_used"])
row("port_flash_bytes", fl, 1, "ports/jpegdec/logs/size.txt", "linker", "flash used from the linker map: %.1f percent of 256 kB; %d B of it is the test images" % (fl / 262144 * 100, int(size["image_bytes"])))
row("port_ram_bytes", ru, 1, "ports/jpegdec/logs/size.txt", "linker", "RAM used from the linker map (%.1f percent of 32 kB): the decoder state is %d B, the C stack 2048 B" % (ru / 32768 * 100, S[0]["state_bytes"]))
row("port_decoder_state_bytes", S[0]["state_bytes"], 3, "ports/jpegdec/logs/run1-summary.json", "serial", "sizeof(JPEGDEC) reported by the board; the same value on the Mac is not comparable (pointer width)")
row("port_repl_checks", S[0]["passed"], 3, "ports/jpegdec/logs/run1-stdout.txt", "serial", "%d of %d checks pass in each of 3 runs: width, height, type, bits per pixel, subsampling, return and error codes, pixel count, byte count, draw calls and pixel CRC equal to the Mac build, over every image, scale and pixel format" % (S[0]["passed"], S[0]["total"]))
hw = 2048 - min(s["stack_free_min"] for s in S)
row("port_stack_guard", hw, 3, "ports/jpegdec/logs/run1-summary.json", "serial", "stack high-water mark in bytes over every decode (2048 B stack painted before each; includes the command loop's frames)")
row("port_lines_changed", 0, 1, "ports/jpegdec/README.md", "by-us", "no line of upstream changed; the board build defines __MCUXPRESSO to avoid the Arduino header")
for t in S[0]["timing"]:
    k = (t["image"], t["scale"]); us = [statistics.median(next(x for x in s["timing"] if (x["image"], x["scale"]) == k)["us"] for s in S)]
    us = round(us[0]); sc = t["scale"] or 1
    var = "%s-%s" % (t["image"], "full" if sc == 1 else "1-%d" % sc)
    row("port_decode_us", us, 3, "ports/jpegdec/logs/run1-summary.json", "serial", "decode() only, callback counts pixels (no CRC), median of 3 decodes in each of 3 runs; %d pixels handed to the callback" % t["pixels"], var=VAR + "-" + var)
    row("port_decode_mpix_per_s", round(t["pixels"] / us, 4), 3, "ports/jpegdec/logs/run1-summary.json", "serial", "output pixels (%d) over the decode time above" % t["pixels"], var=VAR + "-" + var)
tu = next(x for x in S[0]["timing"] if x["image"] == "tulips" and x["scale"] == 0)
row("port_source_mpix_per_s_tulips", round(307200 / statistics.median(next(x for x in s["timing"] if x["image"] == "tulips" and x["scale"] == 0)["us"] for s in S), 4), 3, "ports/jpegdec/logs/run1-summary.json", "serial", "640x480 source pixels over the full-size decode time")
cr = statistics.median(s["clock_ratio_ticks"] for s in S)
row("clock_ratio_board_vs_host", round(cr, 5), 3, "ports/jpegdec/logs/run1-summary.json", "host-clock", "board waits 8 s by its SysTick tick counter and the Mac times the exchange: runs read %s percent over; an 8 s window through USB cannot resolve a clock error, so none is stated" % "/".join("%.2f" % ((s_["clock_ratio_ticks"] - 1) * 100) for s_ in S))
row("port_pillow_max_channel_diff", next(p["max_diff"] for p in PIL if p["image"] == "tulips" and p["scale"] == 1), 1, "ports/jpegdec/logs/pillow-check.txt", "by-us", "tulips full size, RGB8888 output, largest per-channel difference from Pillow 13.0.0 (libjpeg-turbo, smooth chroma upsampling); against djpeg -nosmooth: %d" % next(p["max_diff_djpeg_nosmooth"] for p in PIL if p["image"] == "tulips" and p["scale"] == 1))
