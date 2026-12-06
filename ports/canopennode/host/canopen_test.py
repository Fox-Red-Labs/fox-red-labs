#!/usr/bin/env python3
"""Drives the CANopenNode image on the LP-MSPM0G3519 over its console and checks it.
   <venv with pyserial>/bin/python3 host/canopen_test.py --port /dev/cu.usbmodem<probe serial>1 [--hb-seconds 30] [--skip-bench]
Checks: boot-up message and heartbeat period (Mac clock, 30 s), 1,000 SDO expedited reads and 1,000 writes with every value
compared, one segmented SDO transfer of a 200 byte object compared byte for byte, TPDO count against the commanded rate, an NMT
stop that silences the TPDO, a read of a missing object returning abort 0x06020000, then SDO round trip and frame rate numbers.
Holds the port open for the whole run; prints one line per check and ends CANOPEN CHECK: PASS or FAIL."""
import argparse, os, random, re, statistics, sys, time
import serial

ap = argparse.ArgumentParser()
ap.add_argument("--port", required=True)
ap.add_argument("--hb-seconds", type=float, default=30.0)
ap.add_argument("--skip-bench", action="store_true")
ap.add_argument("--seed", type=int, default=1)
a = ap.parse_args()
random.seed(a.seed)
s = serial.Serial(a.port, 115200, timeout=0.02)
buf = b""
fails = 0
passes = 0
HB_RE = re.compile(r"^HB t=(\d+) node=10 s=(\d+)")

def lines(timeout):
    """Yield (mac_time, line) for every complete line that arrives within timeout seconds."""
    global buf
    end = time.monotonic() + timeout
    while time.monotonic() < end:
        d = s.read(4096)
        now = time.monotonic()
        if d:
            buf += d
            while b"\n" in buf:
                l, buf = buf.split(b"\n", 1)
                yield now, l.decode(errors="replace").strip()

def drain(t=0.3):
    for _ in lines(t): pass

def ask(cmd, key, timeout=5.0):
    """Send a command and return the first reply line starting with key (other event lines are skipped)."""
    s.write((cmd + "\n").encode())
    for _, l in lines(timeout):
        if l.startswith(key): return l
    return None

def check(name, ok, detail=""):
    global fails, passes
    passes += ok; fails += (not ok)
    print(f"{'ok  ' if ok else 'FAIL'} {name}{(': ' + detail) if detail else ''}", flush=True)
    return ok

def field(l, k):
    m = re.search(rf"\b{k}=(\S+)", l)
    return m.group(1) if m else None

drain(0.3)
ask("log 1", "LOG")
ask("nmt start", "NMTCMD")
# --- boot-up message after a reboot, heartbeat period on the Mac clock
s.write(b"reboot\n")
boot = None; hbs = []
t_end = time.monotonic() + a.hb_seconds + 3
READY = None
for now, l in lines(a.hb_seconds + 3):
    if l.startswith("READY"): READY = now
    if l.startswith("BOOT") and boot is None: boot = (now, l)
    m = HB_RE.match(l)
    if m and READY is not None: hbs.append((now, int(m.group(1)), int(m.group(2))))
    if READY and now - READY > a.hb_seconds: break
check("boot-up message (BOOT node=10) after reset", boot is not None, boot[1] if boot else "none seen")
if len(hbs) >= 3:
    mac = [b - a_ for (a_, _, _), (b, _, _) in zip(hbs, hbs[1:])]
    brd = [(b - a_) / 1000 for (_, a_, _), (_, b, _) in zip(hbs, hbs[1:])]
    span_mac = hbs[-1][0] - hbs[0][0]; span_brd = (hbs[-1][1] - hbs[0][1]) / 1000
    mean_mac = span_mac / (len(hbs) - 1)
    check(f"heartbeat period over {a.hb_seconds:.0f} s on the Mac clock", abs(mean_mac - 0.250) < 0.010 and all(s_ == 5 for _, _, s_ in hbs),
          f"{len(hbs)} heartbeats, mean {mean_mac*1000:.1f} ms, min {min(mac)*1000:.0f} max {max(mac)*1000:.0f} (Mac, includes USB jitter); board clock mean {span_brd/(len(hbs)-1)*1000:.1f} ms; all state 5 (operational)")
else:
    check("heartbeat period", False, f"only {len(hbs)} heartbeats")
# --- SDO expedited: 1,000 reads and 1,000 writes
l = ask("info", "INFO"); check("node operational, heartbeat consumer active", l is not None and field(l, "nmt") == "5" and field(l, "hbcons") in ("2", "3"), l or "")
ask("log 0", "LOG")
bad = 0; err = 0
for i in range(1000):
    v8 = random.getrandbits(8); v16 = random.getrandbits(16); v32 = random.getrandbits(32)
    for idx, val, n in ((0x2001, v8, 1), (0x2002, v16, 2), (0x2003, v32, 4)):
        if i % 3 != (idx - 0x2001): continue
        hx = val.to_bytes(n, "little").hex()
        w = ask(f"wr {idx:04X} 0 {hx}", "WR", 3)
        r = ask(f"rd {idx:04X} 0", "RD", 3)
        if w is None or not w.endswith("ok") or r is None or (field(r, "data") or "").lower() != hx or field(r, "len") != str(n):
            bad += 1
            if bad < 5: print("   mismatch", idx, hx, w, r)
check("1,000 SDO expedited write+read pairs (u8, u16, u32), every value compared", bad == 0, f"{1000 - bad} of 1000 pairs match (2000 transfers)")
# --- segmented 200 byte
blob = bytes(random.getrandbits(8) for _ in range(200))
w = ask("wr 2010 0 " + blob.hex(), "WR", 5)
r = ask("rd 2010 0", "RD", 5)
ok = w is not None and w.endswith("ok") and r is not None and (field(r, "data") or "").lower() == blob.hex() and field(r, "len") == "200"
check("segmented SDO, 200 byte object written and read back, byte for byte", ok, f"write {field(w,'us') if w else '?'} us, read {field(r,'us') if r else '?'} us")
# --- missing object
r = ask("rd 5555 0", "ABORT", 3)
check("read of missing object 0x5555 aborts with 0x06020000", r is not None and field(r, "code").upper() == "06020000", r or "no reply")
r = ask("rd 2001 5", "ABORT", 3)
check("read of missing sub-index 0x2001:5 aborts with 0x06090011", r is not None and field(r, "code").upper() == "06090011", r or "no reply")
r = ask("wr 1000 0 01020304", "ABORT", 3)
check("write to read-only 0x1000 aborts with 0x06010002", r is not None and field(r, "code").upper() == "06010002", r or "no reply")
# --- TPDO against the commanded rate, then NMT stop silences it
ask("log 1", "LOG"); ask("nmt start", "NMTCMD"); drain(0.5)
rate = 50; secs = 10.0
ask("rate 0", "RATE"); drain(0.3)
s.write(f"rate {rate}\n".encode())
pdos = []
t0 = None
for now, l in lines(secs + 0.5):
    if l.startswith("RATE"): t0 = now
    if l.startswith("TPDO") and t0 is not None and now - t0 <= secs:
        pdos.append((now, int(field(l, "n")), int(field(l, "t"))))
expect = secs * 1000 / rate
if pdos:
    ns = [p[1] for p in pdos]
    contig = all(b - a_ == 1 for a_, b in zip(ns, ns[1:]))
    brd = (pdos[-1][2] - pdos[0][2]) / (len(pdos) - 1)
    check(f"TPDO count at {rate} ms for {secs:.0f} s on the Mac clock", abs(len(pdos) - expect) <= 0.03 * expect and contig and abs(brd - rate) < 1.0,
          f"{len(pdos)} TPDOs in {secs:.0f} s, expected {expect:.0f}, counter values {ns[0]}..{ns[-1]} {'consecutive' if contig else 'GAPS'}; board clock period {brd:.2f} ms")
else:
    check("TPDO count", False, "none seen")
l = ask("nmt stop", "NMTCMD"); drain(0.1)
quiet = [l_ for _, l_ in lines(2.0) if l_.startswith("TPDO")]
st = ask("info", "INFO")
check("NMT stop silences the TPDO", len(quiet) <= 1 and st is not None and field(st, "nmt") == "4", f"{len(quiet)} TPDO in 2 s after stop (one may already be in flight), nmt state {field(st,'nmt') if st else '?'}")
ask("nmt start", "NMTCMD"); drain(0.5)
resumed = [l_ for _, l_ in lines(1.0) if l_.startswith("TPDO")]
check("NMT start resumes the TPDO", len(resumed) >= 10, f"{len(resumed)} TPDO in 1 s")
ask("rate 0", "RATE"); ask("log 0", "LOG"); drain(0.3)
# --- timing and rate
rd = ask("rtt r 1000", "RTT", 60); print("   ", rd)
wr = ask("rtt w 1000", "RTT", 60); print("   ", wr)
check("1,000 timed SDO reads and 1,000 timed writes with no error", rd is not None and wr is not None and field(rd, "err") == "0" and field(wr, "err") == "0")
if not a.skip_bench:
    for nom, dat in ((500, 0), (500, 2000), (500, 4000), (500, 5000), (500, 8000), (500, 10000), (1000, 0), (1000, 8000), (1000, 10000)):
        b = ask(f"bench {nom} {dat} 3000 8", "BENCH", 30)
        print("   ", b)
        ok = b is not None and "refused" not in b and field(b, "sent") == field(b, "rx") and field(b, "bad") == "0"
        check(f"frames at {nom} kbit/s" + (f" arbitration, {dat} kbit/s data (CAN FD)" if dat else " (classic CAN)"), ok or (b is not None and "refused" in b), (b or "no reply") if not ok else f"{field(b,'rx')} of {field(b,'sent')} frames returned intact, {field(b,'fps')} frames/s")
ask("rate 0", "RATE"); ask("log 1", "LOG")
print(f"CANOPEN CHECK: {'PASS' if fails == 0 else 'FAIL'}  ({passes} checks passed, {fails} failed)")
sys.exit(1 if fails else 0)
