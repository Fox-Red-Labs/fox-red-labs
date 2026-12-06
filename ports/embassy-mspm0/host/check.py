#!/usr/bin/env python3
"""Drive the Embassy line-protocol program on the LP-MSPM0C1104 over its serial port.

  python3 host/check.py --port /dev/cu.usbmodem<probe serial>1 [--round-trips 200] [--toggle-secs 30] [--drift-secs 60]

Three checks, one process holding the port open:
  1. round trips: ping, count, ticks, led on/off/read-back, bad input; every reply checked.
  2. toggle rate: `count` at the start and end of the window, against the Mac's monotonic clock.
  3. tick drift: `ticks` (microseconds from Embassy's time driver) against the Mac's clock over the window.
Exit 0 when everything passes.
"""
import argparse, sys, time
import serial

p = argparse.ArgumentParser()
p.add_argument("--port", required=True, help="/dev/cu.usbmodem<probe serial>1")
p.add_argument("--round-trips", type=int, default=200)
p.add_argument("--toggle-secs", type=float, default=30)
p.add_argument("--drift-secs", type=float, default=60)
a = p.parse_args()

s = serial.Serial(a.port, 115200, timeout=1.0)
time.sleep(0.2)
s.reset_input_buffer()


def cmd(c):
    t0 = time.monotonic()
    s.write(c.encode() + b"\n")
    r = s.readline()
    t1 = time.monotonic()
    return r.decode(errors="replace").strip(), t0, t1


fails = []
def check(name, ok, detail=""):
    print(("PASS " if ok else "FAIL ") + name + (" " + detail if detail else ""))
    if not ok:
        fails.append(name)

cmd("")  # flush a stray byte
s.write(b"\n"); time.sleep(0.1); s.reset_input_buffer()

# 1. round trips
ok = 0; lat = []; last_count = -1; last_ticks = -1; bad = []
for i in range(a.round_trips):
    k = i % 8
    if k == 0: r, t0, t1 = cmd("ping"); good = r == "pong"
    elif k == 1: r, t0, t1 = cmd("count"); good = r.isdigit() and int(r) >= last_count; last_count = int(r) if r.isdigit() else last_count
    elif k == 2: r, t0, t1 = cmd("ticks"); good = r.isdigit() and int(r) > last_ticks; last_ticks = int(r) if r.isdigit() else last_ticks
    elif k == 3: r, t0, t1 = cmd("led on"); good = r == "ok"
    elif k == 4: r, t0, t1 = cmd("led"); good = r == "1"
    elif k == 5: r, t0, t1 = cmd("led off"); good = r == "ok"
    elif k == 6: r, t0, t1 = cmd("led"); good = r == "0"
    else: r, t0, t1 = cmd("bogus"); good = r == "err"
    lat.append((t1 - t0) * 1000)
    if good: ok += 1
    else: bad.append((i, k, r))
lat.sort()
print(f"round trips: {ok} of {a.round_trips} right; latency ms min {lat[0]:.1f} median {lat[len(lat)//2]:.1f} max {lat[-1]:.1f}")
if bad: print("bad:", bad[:5])
check("round trips", ok == a.round_trips, f"{ok}/{a.round_trips}")

# 2. toggle rate
c0, t0, t1 = cmd("count"); m0 = (t0 + t1) / 2
time.sleep(a.toggle_secs)
c1, t0, t1 = cmd("count"); m1 = (t0 + t1) / 2
dn = int(c1) - int(c0); dt = m1 - m0
print(f"toggles: {dn} in {dt:.2f} s on the Mac clock = {dt/dn*1000:.1f} ms each (500 expected); one toggle is {100/dn:.1f} percent of this window, so it cannot show a rate error smaller than that: use host/tick_fit.py")
check("toggle count", abs(dn - dt / 0.5) <= 1.5, f"{dn} toggles, expected {dt/0.5:.1f} +-1.5")

# 3. tick drift
u0, t0, t1 = cmd("ticks"); m0 = (t0 + t1) / 2
time.sleep(a.drift_secs)
u1, t0, t1 = cmd("ticks"); m1 = (t0 + t1) / 2
du = (int(u1) - int(u0)) / 1e6; dm = m1 - m0
ppm = (du - dm) / dm * 1e6
print(f"ticks: {du:.4f} s of Embassy time in {dm:.4f} s of Mac time; drift {ppm:+.0f} ppm ({ppm/1e4:+.3f} percent)")
check("tick drift under 5 percent", abs(ppm) < 50000, f"{ppm:+.0f} ppm")
print("RESULT", "PASS" if not fails else "FAIL " + ",".join(fails))
sys.exit(1 if fails else 0)
