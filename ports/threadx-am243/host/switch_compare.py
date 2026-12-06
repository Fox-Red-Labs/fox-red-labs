#!/usr/bin/env python3
"""Load one RTOS image into the LP-AM243 (RAM only), take its semaphore task-switch time by the PMU cycle counter, write a log.

  switch_compare.py threadx <threadx.out> <log> [--port ...]    ThreadX image from build.sh: sends CSW2 (and CSW) to its console
  switch_compare.py freertos <freertos.out> <log> [--port ...]  FreeRTOS image from build-freertos.sh: reads the lines it prints by itself

Both report cycles per switch (the ARM PMU cycle counter, 1,000-iteration batches, 100 batches, two switches per iteration) as
min, median, mean and max over the batches. The FreeRTOS image also reports its whole-loop time from ClockP_getTimeUsec, the SDK
example's clock. Last line: RESULT <passed> of <total>."""
import os, re, sys, time, argparse
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from threadx_host import load, kv, CPU_MHZ, default_port

def main():
    a = argparse.ArgumentParser()
    a.add_argument("kind", choices=["threadx", "freertos"]); a.add_argument("image"); a.add_argument("log")
    a.add_argument("--port", default=None)
    x = a.parse_args(); x.port = x.port or default_port()
    log = open(x.log, "w"); total = [0, 0]
    b, banner, boot_s = load(os.path.abspath(x.image), x.port, log)
    def check(ok, what):
        total[1] += 1; total[0] += ok
        b.w(("PASS " if ok else "FAIL ") + what)
    b.w("# switch_compare %s %s, %s" % (x.kind, os.path.basename(x.image), time.strftime("%Y-%m-%d %H:%M:%S")))
    check(any("READY" in l for l in banner), "banner seen %.2f s after the load returned: %s" % (boot_s, [l for l in banner if "READY" in l][:1]))
    rows = {}
    if x.kind == "threadx":
        for cmd, tag in (("CSW2", "sem"), ("CSW", "yield")):
            out, _ = b.cmd(cmd, cmd, 15)
            d = kv(out[-1]) if out and out[-1].startswith(cmd) else {}
            if d: rows[tag] = ({k: d[k] / 2000.0 for k in ("min_cycles", "median_cycles", "mean_cycles", "max_cycles")}, None)
            check(bool(d) and d.get("ok") == 1 and d.get("switches") == 200000, "%s: 200,000 switches" % cmd)
    else:
        t0 = time.monotonic(); got = {}
        while time.monotonic() - t0 < 240 and "FR_DONE" not in got:
            l = b.readline(2.0)
            if l is None: continue
            log.write("  < " + l + "\n")
            for tag in ("FR_SEM", "FR_NOTIFY", "FR_DONE"):
                if l.startswith(tag): got[tag] = l
        for tag, name in (("FR_SEM", "sem"), ("FR_NOTIFY", "notify")):
            d = kv(got[tag]) if tag in got else {}
            if d:
                rows[name] = ({k: d[k] / 2000.0 for k in ("min_cycles", "median_cycles", "mean_cycles", "max_cycles")}, d["clockp_total_us"])
            check(bool(d) and d.get("switches") == 200000, "%s: 200,000 switches" % tag)
        check("FR_DONE" in got, "FR_DONE received")
    for name, (r, us) in rows.items():
        s = "RATE %s cycles per switch: min %.1f median %.1f mean %.1f max %.1f; median %.1f ns at %.2f MHz" % (name, r["min_cycles"], r["median_cycles"], r["mean_cycles"], r["max_cycles"], r["median_cycles"] / CPU_MHZ * 1000, CPU_MHZ)
        if us is not None:
            s += "; ClockP whole loop %d us over 200,000 switches = %.1f ns per switch (PMU mean gives %.1f ns)" % (us, us * 1000 / 200000.0, r["mean_cycles"] / CPU_MHZ * 1000)
        b.w(s)
    b.w("RESULT %d of %d" % tuple(total)); log.close()
    sys.exit(0 if total[0] == total[1] else 1)
main()
