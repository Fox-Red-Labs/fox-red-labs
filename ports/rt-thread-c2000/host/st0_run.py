#!/usr/bin/env python3
"""ST0 test host side: reset the board (host/reset.js), read the console for --secs seconds, keep every line with the Mac's
time, and print a verdict. Holds the serial port open for the whole run.
  python3 host/st0_run.py <serial port> <log file> [--secs 60] [--no-reset]
PASS needs: all five thread-entry lines say OK, the last status line is at least secs-3 seconds into the run, every
error / leak / bad counter is 0, and at least 1000 short threads were spawned.  Anything else is FAIL, with the reason."""
import os, re, subprocess, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from ccs_find import ccs_run_sh
import serial
port, logf = sys.argv[1], sys.argv[2]
secs = int(sys.argv[sys.argv.index("--secs") + 1]) if "--secs" in sys.argv else 60
HERE = os.path.dirname(os.path.abspath(__file__))
fromlog = "--from-log" in sys.argv      # re-judge a kept log (arguments: <ignored> <log file>)
if not fromlog:
    s = serial.Serial(port, 115200, timeout=0.05)
    s.reset_input_buffer()
t0 = time.monotonic()
if "--no-reset" not in sys.argv and not fromlog:
    subprocess.run([ccs_run_sh(), HERE + "/reset.js"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=180)
t1 = time.monotonic()           # reset done: the chip is booting
buf = ""; lines = []
if fromlog:
    for l in open(logf):
        if l.startswith("#"): continue
        t, _, rest = l.rstrip("\n").lstrip().partition(" ")
        lines.append((float(t), rest)); end = 0
    class _N:
        def write(self, x): pass
        def flush(self): pass
        def __enter__(self): return self
        def __exit__(self, *a): pass
    out = _N()
else:
    out = open(logf, "w")
with out as f:
    f.write("# reset script took %.1f s\n" % (t1 - t0))
    end = t1 + secs + 5
    while not fromlog and time.monotonic() < end:
        buf += s.read(512).decode("latin1").replace("\r", "")
        while "\n" in buf:
            l, buf = buf.split("\n", 1)
            lines.append((time.monotonic() - t1, l)); f.write("%7.2f %s\n" % lines[-1])
        f.flush()
    f.write("# tail without newline: %r\n" % buf[-120:])
direct = "--direct" in sys.argv
entries = [l for _, l in lines if l.startswith("E ")]
dl = [l for _, l in lines if l.startswith("D ")]
stat = [(t, l) for t, l in lines if l.startswith("T t=")]
why = []
if len(entries) != 5: why.append("entry lines: %d of 5" % len(entries))
bad_e = [l for l in entries if not l.endswith("OK")]
if bad_e and not direct: why.append("%d of %d thread-entry lines BAD" % (len(bad_e), len(entries)))
if direct:
    if not dl: why.append("the direct C thread printed nothing")
    elif not dl[0].endswith("OK"): why.append("direct line BAD")
if not stat: why.append("no status line (console silent after the banner)")
else:
    t = int(re.search(r"t=(\d+)", stat[-1][1]).group(1))
    if t < secs - 3: why.append("status stopped at t=%d s of %d" % (t, secs))
    if not direct:
        last = {}
        for _, l in lines:
            if l[:2] in ("A ", "B ", "C ", "S "): last[l[0]] = l
        for k in "ABC":
            m = re.search(r"calls=(\d+) err=(\d+) leak=(\d+) span=(\d+)", last.get(k, ""))
            if not m: why.append("no line for thread " + k); continue
            if int(m.group(1)) < 1000: why.append("%s calls=%s" % (k, m.group(1)))
            if int(m.group(2)): why.append("%s err=%s" % (k, m.group(2)))
            if int(m.group(3)): why.append("%s leak=%s" % (k, m.group(3)))
        m = re.search(r"spawned=(\d+) bad=(\d+) .*fail=(\d+)", last.get("S", ""))
        if not m: why.append("no spawn line")
        else:
            if int(m.group(1)) < 1000: why.append("spawned=%s" % m.group(1))
            if int(m.group(2)): why.append("bad entries=%s of spawned=%s" % (m.group(2), m.group(1)))
            # fail= counts rt_thread_create calls that found the heap full (retried 5 ms later); it is reported, not a failure
print("status lines: %d; last: %s" % (len(stat), stat[-1][1] if stat else "-"))
for l in entries + dl: print(l)
print("RESULT:", "PASS" if not why else "FAIL (" + "; ".join(why) + ")")
