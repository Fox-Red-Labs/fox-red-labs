#!/usr/bin/env python3
"""Read the clockcheck image's RAM snapshot over a running OpenOCD (Tcl port) and fit each counter to the Mac clock.

  openocd ... -c "tcl_port 16666" -c "gdb_port disabled" -c "telnet_port disabled" -c init -c "reset run"   (left running)
  python3 host/clock_fit.py [--secs 660] [--every 2] [--tcl-port 16666] [--addr 0x20000000] [--csv logs/x.csv]

Fields (12 words): magic seq_a lf bus fcc_sum_lo fcc_sum_hi fcc_n fcc_last clkstatus st_val st_ctrl seq_b.
 lf   = LFCLK cycles (TIMG14 on LFCLK), bus = BUSCLK cycles (TIMG8), fcc = SYSOSC cycles per 32 LFCLK periods.
Prints for lf and bus the slope against the Mac clock (Hz), the in-chip ratios, and a SysTick check.
Each read is stamped with the Mac time before and after the request; the slope uses the midpoint.
"""
import argparse, socket, time

p = argparse.ArgumentParser()
p.add_argument("--secs", type=float, default=660)
p.add_argument("--every", type=float, default=2.0)
p.add_argument("--tcl-port", type=int, default=16666)
p.add_argument("--addr", default="0x20000000")
p.add_argument("--csv", default="")
a = p.parse_args()

sock = socket.create_connection(("127.0.0.1", a.tcl_port), timeout=5)


def tcl(cmd):
    sock.sendall(cmd.encode() + b"\x1a")
    buf = b""
    while not buf.endswith(b"\x1a"):
        buf += sock.recv(4096)
    return buf[:-1].decode().strip()


def snap():
    t0 = time.monotonic()
    r = tcl(f"read_memory {a.addr} 32 12")
    t1 = time.monotonic()
    w = [int(x, 0) for x in r.split()]
    return t0, t1, w


def fit(xs, ys):
    n = len(xs); mx = sum(xs) / n; my = sum(ys) / n
    sxx = sum((x - mx) ** 2 for x in xs); sxy = sum((x - mx) * (y - my) for x, y in zip(xs, ys))
    b = sxy / sxx
    res = [y - (my + b * (x - mx)) for x, y in zip(xs, ys)]
    se = (sum(r * r for r in res) / (n - 2) / sxx) ** 0.5
    return b, se, max(abs(r) for r in res)


rows = []; torn = 0
start = time.monotonic(); k = 0
while time.monotonic() - start < a.secs:
    d = start + k * a.every - time.monotonic(); k += 1
    if d > 0: time.sleep(d)
    t0, t1, w = snap()
    if w[0] != 0xC1104FCC or w[1] != w[11]:
        torn += 1; continue
    rows.append((t0, t1, w))
n = len(rows)
if a.csv:
    with open(a.csv, "w") as f:
        f.write("t_send,t_recv,lf,bus,fcc_sum,fcc_n,fcc_last,clkstatus,st_val,st_ctrl\n")
        for t0, t1, w in rows:
            f.write(f"{t0:.6f},{t1:.6f},{w[2]},{w[3]},{w[4] | (w[5] << 32)},{w[6]},{w[7]},{w[8]:#x},{w[9]},{w[10]:#x}\n")
print(f"{n} samples, {torn} torn or bad reads, {rows[-1][1]-rows[0][0]:.1f} s on the Mac clock; CLKSTATUS {rows[-1][2][8]:#x}")
lat = sorted((r[1] - r[0]) * 1000 for r in rows)
print(f"SWD read round trip ms: min {lat[0]:.2f} median {lat[n//2]:.2f} p95 {lat[int(n*.95)]:.2f} max {lat[-1]:.2f}")


def unwrap(vals):
    out = []; off = 0; prev = None
    for v in vals:
        if prev is not None and v < prev: off += 1 << 32
        out.append(v + off); prev = v
    return out


tm = [(r[0] + r[1]) / 2 for r in rows]
lf = unwrap([r[2][2] for r in rows]); bus = unwrap([r[2][3] for r in rows])
res = {}
for name, ys, nom in (("lf (LFCLK, TIMG14)", lf, 32768.0), ("bus (BUSCLK, TIMG8)", bus, 24e6)):
    b, se, mx = fit(tm, ys)
    res[name] = b
    print(f"{name}: {b:.3f} Hz on the Mac clock = {(b/nom-1)*100:+.4f} percent against {nom:g} Hz, std error {se/nom*1e6:.2f} ppm, largest residual {mx:.1f} counts")
b_lf, b_bus = res["lf (LFCLK, TIMG14)"], res["bus (BUSCLK, TIMG8)"]
print(f"in-chip ratio bus/lf from the timers: {b_bus/b_lf:.4f} (nominal {24e6/32768:.4f})")
fs = [(r[2][4] | (r[2][5] << 32), r[2][6]) for r in rows]
dS = fs[-1][0] - fs[0][0]; dN = fs[-1][1] - fs[0][1]
fcc_ratio = dS / (dN * 32)
print(f"FCC: {dN} measurements of 32 LFCLK periods, mean {dS/dN:.3f} SYSOSC cycles each; SYSOSC/LFCLK = {fcc_ratio:.4f} (nominal {24e6/32768:.4f}, {(fcc_ratio/(24e6/32768)-1)*100:+.4f} percent)")
print(f"FCC last readings: {rows[-1][2][7]} ({(rows[-1][2][7]/(32*24e6/32768)-1)*100:+.3f} percent of nominal for one reading)")
# SysTick: delta of VAL (counts down, 24 bit) against delta of bus counter, per pair of samples
ok = bad = 0; zero = 0
for i in range(1, n):
    ws, wp = rows[i][2], rows[i - 1][2]
    dst = (wp[9] - ws[9]) & 0xFFFFFF
    dbus = (ws[3] - wp[3]) & 0xFFFFFF
    if ws[9] == 0 and wp[9] == 0: zero += 1
    elif abs(((dst - dbus + 0x800000) & 0xFFFFFF) - 0x800000) <= 64: ok += 1
    else: bad += 1
print(f"SysTick: CTRL read back {rows[-1][2][10]:#x}; {ok} of {n-1} sample pairs have SysTick change equal to the BUSCLK change (+-64 cycles mod 2^24), {bad} differ, {zero} read 0 both times")
