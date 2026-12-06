#!/usr/bin/env python3
"""Check the Mac's own clock against network time over many minutes.

  python3 host/ntp_fit.py [--secs 660] [--every 5] [--server time.apple.com]

Asks an NTP server (plain SNTP over UDP) every few seconds. For each answer it keeps the server's transmit time and
the Mac's monotonic clock at the midpoint of the exchange, then fits a line: slope 1.000000 means the Mac's
monotonic clock runs at the rate of network time. Network delay changes only the scatter, not the slope.
Prints the slope in ppm, its standard error, and the Mac's time.time() against monotonic for comparison.
"""
import argparse, socket, struct, time

p = argparse.ArgumentParser()
p.add_argument("--secs", type=float, default=660)
p.add_argument("--every", type=float, default=5.0)
p.add_argument("--server", default="time.apple.com")
a = p.parse_args()
NTP_EPOCH = 2208988800


def query():
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); s.settimeout(2)
    pkt = b"\x1b" + 47 * b"\0"
    t0 = time.monotonic(); s.sendto(pkt, (a.server, 123)); d, _ = s.recvfrom(512); t1 = time.monotonic()
    sec, frac = struct.unpack("!II", d[40:48])
    return t0, t1, sec - NTP_EPOCH + frac / 2**32


rows = []; start = time.monotonic(); k = 0
while time.monotonic() - start < a.secs:
    dly = start + k * a.every - time.monotonic(); k += 1
    if dly > 0: time.sleep(dly)
    try: rows.append(query())
    except OSError: pass
# keep the 60 percent of exchanges with the shortest round trip (least queueing delay)
rt = sorted(rows, key=lambda r: r[1] - r[0])[: max(10, int(len(rows) * 0.6))]
rt.sort()
xs = [(r[0] + r[1]) / 2 for r in rt]; ys = [r[2] for r in rt]
n = len(xs); mx = sum(xs) / n; my = sum(ys) / n
sxx = sum((x - mx) ** 2 for x in xs); b = sum((x - mx) * (y - my) for x, y in zip(xs, ys)) / sxx
se = (sum((y - my - b * (x - mx)) ** 2 for x, y in zip(xs, ys)) / (n - 2) / sxx) ** 0.5
lat = sorted((r[1] - r[0]) * 1000 for r in rows)
print(f"{len(rows)} answers, {n} kept; round trip ms min {lat[0]:.1f} median {lat[len(lat)//2]:.1f}")
print(f"server time against the Mac monotonic clock: slope {b:.7f} = {(b-1)*1e6:+.1f} ppm, std error {se*1e6:.1f} ppm over {xs[-1]-xs[0]:.0f} s")
