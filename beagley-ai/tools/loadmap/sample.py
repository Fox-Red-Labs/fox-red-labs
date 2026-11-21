#!/usr/bin/env python3
"""One line of JSON a second: where the chip's work is. Runs on the board.

  sample.py SECONDS OUT.jsonl [process-name-pattern]

Each line: monotonic time, per-core busy share from /proc/stat, GPU use from the PowerVR driver's status file, the three
thermal zones, fan PWM, A53 clock, interrupt counts for the lines that show which block is working (codec, GPU, C7x
mailboxes, USB, HDMI bridge), and for every thread of the processes whose command line matches the pattern: CPU ticks
and the core it last ran on. The first and last lines also carry CPU ticks for every process, for the "who else" table.
"""
import glob
import json
import re
import sys
import time

D = float(sys.argv[1])
OUT = sys.argv[2]
PAT = re.compile(sys.argv[3] if len(sys.argv) > 3 else r"play\.py|frame_run\.py")
IRQ = re.compile(r"vpu_irq|pvrsrvkm|mbox-|mailbox|xhci|4-004c|i2c|arch_timer|IPI|mmc|eth|uvc")


def cores():
    r = {}
    for ln in open("/proc/stat"):
        if ln.startswith("cpu"):
            p = ln.split()
            v = list(map(int, p[1:9]))
            r[p[0]] = [sum(v), v[3] + v[4], v[5] + v[6]]       # total, idle+iowait, irq+softirq
    return r


def irqs():
    r = {}
    for ln in open("/proc/interrupts"):
        p = ln.split()
        if len(p) > 5 and p[0].endswith(":") and IRQ.search(ln):
            r[p[0][:-1] + " " + " ".join(p[5:])[-40:]] = [int(x) for x in p[1:5] if x.isdigit()]
    return r


def gpu():
    try:
        s = open("/sys/kernel/debug/pvr/status").read()
        m = re.search(r"GPU Utilisation:\s*(\d+)%", s)
        return int(m.group(1)) if m else None
    except OSError:
        return None


def rd(p, d=None):
    try:
        return open(p).read().strip()
    except OSError:
        return d


def pstat(path):
    s = open(path).read()
    i = s.rindex(")")
    f = s[i + 2:].split()
    return s[s.index("(") + 1:i], int(f[11]) + int(f[12]), int(f[36])


PIDS, PIDS_T = [], 0.0


def pids():
    """Processes that match the pattern; the list is rebuilt every 10 s, not every second (the scan costs CPU)."""
    global PIDS, PIDS_T
    if time.monotonic() - PIDS_T > 10:
        PIDS, PIDS_T = [], time.monotonic()
        for p in glob.glob("/proc/[0-9]*/cmdline"):
            try:
                cl = open(p).read().replace("\0", " ")
                if PAT.search(cl) and "sample.py" not in cl:
                    PIDS.append(p.split("/")[2])
            except OSError:
                pass
    return PIDS


def mem():
    r = {}
    for ln in open("/proc/meminfo"):
        k, v = ln.split(":")
        if k in ("MemFree", "MemAvailable", "Cached", "CmaFree", "Dirty"):
            r[k] = int(v.split()[0]) // 1024
    for ln in open("/proc/vmstat"):
        k, v = ln.split()
        if k in ("pgscan_kswapd", "pgscan_direct", "compact_stall", "cma_alloc_success", "cma_alloc_fail", "pgmajfault"):
            r[k] = int(v)
    return r


def threads():
    r = {}
    for pid in pids():
        try:
            for t in glob.glob("/proc/%s/task/*/stat" % pid):
                nm, tk, cpu = pstat(t)
                r["%s/%s %s" % (pid, t.split("/")[4], nm)] = [tk, cpu]
        except (OSError, ValueError):
            pass
    return r


def allprocs():
    r = {}
    for p in glob.glob("/proc/[0-9]*/stat"):
        try:
            nm, tk, cpu = pstat(p)
            r["%s %s" % (p.split("/")[2], nm)] = tk
        except (OSError, ValueError):
            pass
    return r


end = time.monotonic() + D
with open(OUT, "w") as f:
    first = True
    while True:
        now = time.monotonic()
        last = now >= end
        d = {"t": round(now, 3), "cores": cores(), "gpu": gpu(),
             "temp": [int(rd(z + "/temp", 0)) for z in sorted(glob.glob("/sys/class/thermal/thermal_zone*"))],
             "pwm": rd(glob.glob("/sys/class/hwmon/hwmon*/pwm1")[0]) if glob.glob("/sys/class/hwmon/hwmon*/pwm1") else None,
             "khz": rd("/sys/devices/system/cpu/cpu0/cpufreq/scaling_cur_freq"),
             "irq": irqs(), "thr": threads(), "mem": mem()}
        if first or last:
            d["procs"] = allprocs()
            first = False
        f.write(json.dumps(d) + "\n")
        f.flush()
        if last:
            break
        time.sleep(max(0.0, 1.0 - (time.monotonic() - now)))
