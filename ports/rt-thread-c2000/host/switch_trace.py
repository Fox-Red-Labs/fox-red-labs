#!/usr/bin/env python3
"""Run `switch_trace` on the FRL_TRACE build and turn the stamp dump into per-stage cycle counts.
  /usr/bin/python3 host/switch_trace.py /dev/cu.usbmodem<serial>1 [--reset] > logs/switch-trace-run1.txt
Holds the serial port open for the whole run. Prints the board's raw dump first, then the analysis.
Stamp word: id in bits 15..12, low 12 bits of CPU timer 1 (a down counter, one count per cycle) in bits 11..0.
Stages (ids): 0 yield call, 1 switch request, 2 request done, 3 switch interrupt entered, 4 save done, 5 restore done, 6 yield returned."""
import statistics, subprocess, sys, time, os
import serial

port = sys.argv[1]
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from ccs_find import ccs_run_sh
s = serial.Serial(port, 115200, timeout=0.05)

def read_until(end_text, timeout):
    buf = ""; end = time.monotonic() + timeout
    while time.monotonic() < end:
        buf += s.read(2048).decode("latin1")
        if end_text in buf:
            break
    return buf

if "--reset" in sys.argv:
    s.reset_input_buffer()
    subprocess.run([ccs_run_sh(), HERE + "/reset.js"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=120)
    read_until("msh >", 10)
s.reset_input_buffer()
cmd = "switch_trace" + (" " + sys.argv[sys.argv.index("--n") + 1] if "--n" in sys.argv else "") + "\r"
for ch in cmd:
    s.write(ch.encode()); s.flush(); time.sleep(0.004)
out = read_until("TRC end main", 40).replace("\r", "")
print(out)

def sections(text):
    d = {}; cur = None
    for line in text.split("\n"):
        if line.startswith("TRC end"): cur = None
        elif line.startswith("TRC "): cur = line.split()[1]; d[cur] = []
        elif line.startswith("T ") and cur: d[cur] += [int(x, 16) for x in line[2:].split()]
    return d

def dlt(a, b):   # timer counts down; a earlier, b later
    return ((a & 0xFFF) - (b & 0xFFF)) & 0xFFF

def stats(v):
    v = sorted(v)
    return (v[0], statistics.median(v), v[-1], len(v)) if v else None

d = sections(out)
print("=== analysis ===")
for name, ids in (("cal_cc", (0, 6)), ("cal_aa", (1, 2)), ("cal_gg", (8, 9))):
    w = d.get(name, []); v = []
    for i in range(len(w) - 1):
        if w[i] >> 12 == ids[0] and w[i + 1] >> 12 == ids[1]: v.append(dlt(w[i], w[i + 1]))
    print("%s back-to-back stamp pair: min/median/max/n = %s" % (name, stats(v)))
LABEL = {0: "yield called", 1: "switch requested (rt_hw_context_switch entered)", 2: "request done", 3: "switch interrupt entered", 4: "context saved",
         5: "context restored, before IRET", 6: "yield returned", 8: "interrupt disable (after INTM set)", 9: "interrupt enable (before INTM clear)"}
def records(w):
    """Split the stamp stream at id 0; return {pattern: [ [deltas...] ]}, deltas between consecutive stamps and from the last stamp to the next id 0."""
    out = {}; starts = [i for i, x in enumerate(w) if x >> 12 == 0]
    for a, b in zip(starts, starts[1:] + [None]):
        if b is None: continue
        ids = tuple(x >> 12 for x in w[a:b + 1])
        r = [dlt(w[a + k], w[a + k + 1]) for k in range(len(ids) - 1)]
        out.setdefault(ids, []).append(r)
    return out
for sec in ("nosw", "main"):
    rec = records(d.get(sec, []))
    total = sum(len(v) for v in rec.values())
    print("--- %s: %d records, %d distinct stamp sequences" % (sec, total, len(rec)))
    for ids, rows in sorted(rec.items(), key=lambda kv: -len(kv[1])):
        if len(rows) < max(5, total // 50): continue
        print("sequence %s, n=%d" % ("-".join(str(i) for i in ids[:-1]) + "-(next 0)", len(rows)))
        for k in range(len(ids) - 1):
            print("  %-48s -> %-48s min/median/max = %s" % (LABEL[ids[k]], LABEL[ids[k + 1]], stats([r[k] for r in rows])[:3]))
        tot = [sum(r) for r in rows]
        print("  sum of the intervals (one yield-to-yield period): min/median/max = %s" % (stats(tot)[:3],))
