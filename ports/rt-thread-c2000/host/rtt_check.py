#!/usr/bin/env python3
"""Drive the RT-Thread msh shell on the LAUNCHXL-F2800137 over its serial console and check the answers.
  /usr/bin/python3 host/rtt_check.py /dev/cu.usbmodem<serial>1 [--reset] [--window 30] > logs/run1.txt
--reset  System-Reset the chip first through the debug probe (host/reset.js) and time the boot to the first prompt.
--window seconds for the tick-accuracy measurement (default 30); the software-timer test always runs 10 s.
Holds the serial port open for the whole run. Prints one PASS/FAIL line per check, then a RESULT line and the measured numbers."""
import os, re, subprocess, sys, time
import serial

port = sys.argv[1]
EXPECT_VERSION = os.environ.get("FRL_EXPECT_VERSION", "5.3.0")   # 5.4.0 for RT-Thread master (recheck 2026-12-20)
do_reset = "--reset" in sys.argv
window = float(sys.argv[sys.argv.index("--window") + 1]) if "--window" in sys.argv else 30.0
HERE = __import__("os").path.dirname(__import__("os").path.abspath(__file__))
sys.path.insert(0, HERE)
from ccs_find import ccs_run_sh

s = serial.Serial(port, 115200, timeout=0.05)
fails = 0
passes = 0
nums = {}

def read_until_prompt(timeout):
    buf = ""; end = time.monotonic() + timeout
    while time.monotonic() < end:
        buf += s.read(512).decode("latin1")
        if buf.endswith("msh >"):
            break
    return buf, time.monotonic()

def send(cmd, timeout=6.0):
    """Send one line a character at a time, return (text between echo and prompt, time the prompt arrived)."""
    s.reset_input_buffer()
    for ch in cmd + "\r":
        s.write(ch.encode()); s.flush(); time.sleep(0.004)
    buf, t = read_until_prompt(timeout)
    body = buf.replace("\r", "")
    lines = body.split("\n")
    if lines and lines[0].strip() == cmd.strip():
        lines = lines[1:]
    text = "\n".join(lines)
    if text.endswith("msh >"):
        text = text[:-5]
    return text.strip(), t

def check(name, ok, detail=""):
    global fails, passes
    if ok: passes += 1
    else: fails += 1
    print(("PASS " if ok else "FAIL ") + name + (" | " + detail if detail else ""))

# 0. boot
t_boot = None
if do_reset:
    s.reset_input_buffer()
    t0 = time.monotonic()
    subprocess.run([ccs_run_sh(), HERE + "/reset.js"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=120)
    t_reset_done = time.monotonic()
    buf, t_prompt = read_until_prompt(10.0)
    nums["boot_banner_seen"] = "Thread Operating System" in buf
    nums["reset_script_s"] = round(t_reset_done - t0, 2)
    check("boot banner and prompt", "Thread Operating System" in buf and buf.endswith("msh >"), "after reset: " + repr(buf[-60:]))
else:
    s.write(b"\r"); buf, _ = read_until_prompt(2.0)
    check("prompt", buf.endswith("msh >"), repr(buf[-30:]))

# 1. version
out, _ = send("version")
check("version", EXPECT_VERSION in out and "Thread Operating System" in out, out.replace("\n", " / ")[:100])

# 2. list thread
out, _ = send("list thread")
rows = {}
for l in out.split("\n"):
    m = re.match(r"^(\S+)\s+(\d+)\s+(ready|running|suspend|init|close)\s+0x([0-9a-f]+)\s+0x([0-9a-f]+)\s+(\d+)%", l.strip())
    if m: rows[m.group(1)] = (int(m.group(2)), m.group(3), int(m.group(4), 16), int(m.group(5), 16), int(m.group(6)))
for n in ("tidle0", "tshell", "demoA", "demoB"):
    check("list thread has " + n, n in rows, str(rows.get(n)))
for n, r in rows.items():
    check("stack use sane " + n, 0 < r[4] < 80 and r[3] > r[2], "pri=%d %s sp=%d size=%d words used=%d%%" % (r[0], r[1], r[2], r[3], r[4]))
nums["threads"] = {n: {"prio": r[0], "stack_words": r[3], "used_pct": r[4]} for n, r in rows.items()}

# 3. list sem, list mutex, list timer
out, _ = send("list sem")
check("list sem", all(x in out for x in ("job_a", "job_b", "pp_a", "pp_b", "shrx")), out.replace("\n", " / ")[:140])
out, _ = send("list mutex")
check("list mutex", "mtx" in out and "heap" in out, out.replace("\n", " / ")[-80:])
out, _ = send("list timer")
check("list timer", "current tick:0x" in out and "tshell" in out, out.replace("\n", " / ")[-80:])

# 4. info and heap before the demos
out, _ = send("rtt_info")
m = re.search(r"sysclk=(\d+) Hz tick_hz=(\d+) heap_words=(\d+) used=(\d+) max_used=(\d+)\s+rtt_info2: demo_stack=(\d+) rx_overruns=(\d+) boot_cycles=(\d+)", out)
check("rtt_info", bool(m) and int(m.group(1)) == 120000000, out)
heap_used0 = int(m.group(4)) if m else -1
nums["heap_words"] = int(m.group(3)) if m else None
if m: nums["boot_cycles_to_main"] = int(m.group(8))

# 5. semaphore ping-pong
out, _ = send("sem_demo 1000", 30.0)
m = re.search(r"passes=(\d+) of (\d+) cycles=(\d+) cycles_per_pass=(\d+) (PASS|FAIL)", out)
check("sem_demo 1000 passes", bool(m) and m.group(1) == "1000" and m.group(5) == "PASS", out)
if m: nums["sem_cycles_per_pass"] = int(m.group(4)); nums["sem_total_cycles"] = int(m.group(3))

# 6. mutex priority inheritance
out, _ = send("mutex_demo", 15.0)
check("mutex_demo priority inheritance", "PASS" in out and "held=3" in out and "order=ABM" in out, out)

# 7. context switch
out, _ = send("yield_bench 2000", 30.0)
m = re.search(r"yields=(\d+) cycles=(\d+) cycles_per_switch=(\d+)", out)
check("yield_bench", bool(m) and m.group(1) == "4000", out)
if m: nums["yield_cycles_per_switch"] = int(m.group(3)); nums["yield_total_cycles"] = int(m.group(2))

# 8. software timer, 10 s by the host's clock; tick_now at both ends
out, tA = send("tick_now")
mA = re.search(r"tick=(\d+) cycles=(\d+)", out)
out, tS = send("tmr_start 100")
check("tmr_start", "tmr_start: period=100" in out, out)
time.sleep(max(0.0, 10.0 - (time.monotonic() - tS)))
out, tE = send("tmr_stop")
m = re.search(r"count=(\d+) first_tick=(\d+) last_tick=(\d+) tick=(\d+)", out)
host_s = tE - tS
if m:
    cnt, first, last = int(m.group(1)), int(m.group(2)), int(m.group(3))
    per = (last - first) / (cnt - 1) if cnt > 1 else 0
    check("timer count in 10 s", 99 <= cnt <= 101, "count=%d host_elapsed=%.3f s" % (cnt, host_s))
    check("timer period 100 ticks", abs(per - 100.0) < 0.5, "mean period %.2f ticks" % per)
    kernel_s = (last - first) / 1000.0
    nums["timer_count_10s"] = cnt; nums["timer_host_s"] = round(host_s, 3); nums["timer_period_ticks"] = round(per, 3)
else:
    check("timer count in 10 s", False, out)

# 9. tick accuracy over a longer window
out, t0 = send("tick_now"); m0 = re.search(r"tick=(\d+) cycles=(\d+)", out)
time.sleep(window)
out, t1 = send("tick_now"); m1 = re.search(r"tick=(\d+) cycles=(\d+)", out)
if m0 and m1:
    dt_host = t1 - t0
    dtick = (int(m1.group(1)) - int(m0.group(1))) & 0xFFFFFFFF
    dcyc = (int(m1.group(2)) - int(m0.group(2))) & 0xFFFFFFFF
    ppm = (dtick / 1000.0 - dt_host) / dt_host * 1e6
    wraps = round((dt_host * 120e6 - dcyc) / 2**32)   # the 32-bit cycle counter wraps every 35.8 s
    ppm_cyc = ((dcyc + wraps * 2**32) / 120e6 - dt_host) / dt_host * 1e6
    check("tick accuracy (informational window %.0f s)" % window, abs(ppm) < 20000, "kernel %.3f s vs Mac %.3f s: %+.0f ppm (cycle counter %+.0f ppm)" % (dtick / 1000.0, dt_host, ppm, ppm_cyc))
    nums["tick_ppm"] = round(ppm); nums["cycles_ppm"] = round(ppm_cyc); nums["tick_window_host_s"] = round(dt_host, 3); nums["tick_window_kernel_ticks"] = dtick
else:
    check("tick accuracy", False, "no tick_now answer")

# 10. no leak, stacks after the demos, shell still alive after a bad command
out, _ = send("rtt_info")
m = re.search(r"used=(\d+) max_used=(\d+)", out)
check("heap returns to start level", bool(m) and int(m.group(1)) == heap_used0, "used before=%d after=%s" % (heap_used0, m.group(1) if m else "?"))
if m: nums["heap_max_used"] = int(m.group(2))
out, _ = send("list thread")
rows2 = {}
for l in out.split("\n"):
    mm = re.match(r"^(\S+)\s+(\d+)\s+(\w+)\s+0x([0-9a-f]+)\s+0x([0-9a-f]+)\s+(\d+)%", l.strip())
    if mm: rows2[mm.group(1)] = int(mm.group(6))
check("stack use after demos", all(rows2.get(n, 100) < 80 for n in ("tidle0", "tshell", "demoA", "demoB")), str(rows2))
nums["threads_after"] = rows2
out, _ = send("nosuchcommand")
check("bad command answered", "command not found" in out, out)
out, _ = send("version")
check("shell alive", EXPECT_VERSION in out)

print("RESULT %d passed, %d failed" % (passes, fails))
print("NUMBERS " + repr(nums))
sys.exit(1 if fails else 0)
