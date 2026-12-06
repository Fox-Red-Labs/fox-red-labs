#!/usr/bin/env python3
"""Load a SPEED=1 image, run SQLite's speedtest1 at a small size over the prompt, save its output.
  speedtest_run.py <image.out> <log> "<size> <testset>" ...   one ".speedtest" line per quoted argument, e.g. "1 cte" "1 star"
"""
import glob, os, re, subprocess, sys, time, serial
HERE = os.path.dirname(os.path.abspath(__file__)); REPO = os.path.abspath(os.path.join(HERE, "..", "..", ".."))
def find_ccs_run():
    ccs = os.environ.get("FRL_CCS", "")
    for c in ((os.path.join(ccs, "scripting", "run.sh"), os.path.join(ccs, "ccs", "scripting", "run.sh")) if ccs else ()):
        if os.path.isfile(c): return c
    roots = ["/Applications/ti", os.path.expanduser("~/ti")] + ([os.environ["FRL_TI_ROOT"]] if os.environ.get("FRL_TI_ROOT") else [])
    for r in roots:
        hits = sorted(glob.glob(os.path.join(r, "ccs*", "ccs", "scripting", "run.sh")))
        if hits: return hits[-1]
    sys.exit("CCStudio scripting/run.sh not found: install CCStudio or set FRL_CCS to its ccs folder")
def default_port():
    p = os.environ.get("FRL_PORT")
    if p: return p
    hits = sorted(glob.glob("/dev/cu.usbmodem*1"))
    if len(hits) == 1: return hits[0]
    sys.exit("set FRL_PORT: %s" % ("several probes found: " + ", ".join(hits) if hits else "no /dev/cu.usbmodem*1 console found"))
img, log = os.path.abspath(sys.argv[1]), sys.argv[2]
with serial.Serial(default_port(), 115200, timeout=0.5) as p:
    time.sleep(0.5); p.reset_input_buffer()
    r = subprocess.run([find_ccs_run(), os.path.join(REPO, "am243x/tools/ram_run.js"), img], capture_output=True, text=True, timeout=240)
    if "FRL_RUN" not in r.stdout: sys.exit("load failed")
    b = b""; t = time.time()
    while b"READY" not in b and time.time() - t < 20: b += p.read(1024)
    f = open(log, "w")
    for ts in sys.argv[3:]:
        p.write((".speedtest %s\n" % ts).encode()); p.flush()
        b = b""; t = time.time()
        while time.time() - t < 300 and not re.search(rb"\nOK -?\d+ \d+", b.replace(b"\r", b"")) and b"rror" not in b:
            c = p.read(4096); b += c
            if c: f.write(c.decode("latin-1").replace("\r", "")); f.flush()
        time.sleep(0.5); c = p.read(4096); f.write(c.decode("latin-1").replace("\r", "")); f.flush()
        if b"rror" in b: break
