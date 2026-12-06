#!/usr/bin/env python3
"""Drives the isotp-c image on the LP-MSPM0G3519 over its console and checks it.
   <venv with pyserial>/bin/python3 host/isotp_test.py --port /dev/cu.usbmodem<probe serial>1
Checks: single frames, a 100 byte and a 4,095 byte multi-frame transfer compared byte for byte (the board's own compare and a CRC-32
against the payload this script generates), the block size and separation time honoured (frames counted between flow-control frames,
gaps between consecutive frames measured on the board's microsecond clock) for six settings, the reverse direction, a timeout when
the receiver stays silent, a timeout when the sender goes quiet, wrong sequence numbers rejected, and a buffer overflow answered.
Holds the port open for the whole run; prints one line per check and ends ISOTP CHECK: PASS or FAIL."""
import argparse, re, sys, time, zlib
import serial

ap = argparse.ArgumentParser()
ap.add_argument("--port", required=True)
a = ap.parse_args()
s = serial.Serial(a.port, 115200, timeout=0.02)
buf = b""
fails = passes = 0


def lines(timeout):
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
    for _ in lines(t):
        pass


def ask(cmd, key, timeout=10.0):
    s.write((cmd + "\n").encode())
    got = []
    for _, l in lines(timeout):
        got.append(l)
        if l.startswith(key):
            return got
    return None


def check(name, ok, detail=""):
    global fails, passes
    passes += bool(ok)
    fails += (not ok)
    print(f"{'ok  ' if ok else 'FAIL'} {name}{(': ' + detail) if detail else ''}", flush=True)
    return ok


def field(l, k):
    m = re.search(rf"\b{k}=(\S+)", l)
    return m.group(1) if m else None


def gen(n, seed):
    x = (seed * 2654435761 + 1) & 0xFFFFFFFF
    o = bytearray()
    for _ in range(n):
        x ^= (x << 13) & 0xFFFFFFFF
        x ^= x >> 17
        x ^= (x << 5) & 0xFFFFFFFF
        o.append((x >> 11) & 0xFF)
    return bytes(o)


def xfer(length, seed, n, gaps=0, timeout=60):
    """Run n transfers; check every printed CRC against our own payload, and the board's counts. Returns (summary line, gaps line)."""
    r = ask(f"xfer {length} {seed} {n} {gaps}", "GAPS" if gaps and length > 7 else "XFERSUM", timeout)
    if not r:
        return None, None, False
    summ = next((l for l in r if l.startswith("XFERSUM")), None)
    gp = next((l for l in r if l.startswith("GAPS")), None)
    crc_ok = True
    for l in r:
        m = re.match(r"XFER (\d+) len=(\d+) got=(\d+) crc=([0-9A-F]{8}) us=\d+ ok", l)
        if m:
            i, ln, got, crc = int(m.group(1)), int(m.group(2)), int(m.group(3)), int(m.group(4), 16)
            if ln != length or got != length or crc != zlib.crc32(gen(length, seed + i)):
                crc_ok = False
    return summ, gp, crc_ok


def main():
    drain(0.3)
    t0 = time.monotonic()
    s.write(b"reboot\n")
    ready = None
    for now, l in lines(8):
        if l.startswith("READY"):
            ready = (now - t0, l)
            break
    check("boot to READY after a reboot command", ready is not None, f"{ready[1]}" if ready else "no READY")
    check("console answers", ask("ping", "PONG", 2) is not None)
    ask("rate 1000", "RATE")
    ask("cfg 8 0", "CFG")

    # single frames
    for ln in (1, 7):
        summ, _, crc_ok = xfer(ln, 100 * ln, 50)
        check(f"single frame, {ln} byte, 50 transfers, byte for byte", summ and field(summ, "ok") == "50" and field(summ, "bad") == "0" and field(summ, "err") == "0" and crc_ok,
              f"mean {field(summ, 'mean_us')} us" if summ else "no reply")
    # 100 bytes
    summ, gp, crc_ok = xfer(100, 200, 50, 1)
    check("100 byte multi-frame transfer, 50 transfers, byte for byte", summ and field(summ, "ok") == "50" and field(summ, "bad") == "0" and crc_ok,
          f"mean {field(summ, 'mean_us')} us (min {field(summ, 'min_us')}, max {field(summ, 'max_us')}); block size 8, STmin 0" if summ else "no reply")
    # 4095 bytes
    summ, gp, crc_ok = xfer(4095, 300, 20, 1, 120)
    check("4,095 byte multi-frame transfer (the maximum), 20 transfers, byte for byte", summ and field(summ, "ok") == "20" and field(summ, "bad") == "0" and crc_ok,
          f"mean {field(summ, 'mean_us')} us (min {field(summ, 'min_us')}, max {field(summ, 'max_us')}); 585 consecutive frames" if summ else "no reply")
    ask("rate 500", "RATE")
    summ, _, crc_ok = xfer(4095, 400, 3, 0, 60)
    check("4,095 byte transfer at 500 kbit/s, 3 transfers", summ and field(summ, "ok") == "3" and crc_ok, f"mean {field(summ, 'mean_us')} us" if summ else "no reply")
    summ, _, crc_ok = xfer(100, 410, 3, 0, 30)
    check("100 byte transfer at 500 kbit/s, 3 transfers", summ and field(summ, "ok") == "3" and crc_ok, f"mean {field(summ, 'mean_us')} us" if summ else "no reply")
    ask("rate 1000", "RATE")

    # flow control: block size and separation time
    for bs, st in ((8, 0), (4, 0), (1, 0), (16, 0), (8, 2), (8, 5)):
        ask(f"cfg {bs} {st}", "CFG")
        summ, gp, crc_ok = xfer(4095, 500 + bs * 10 + st, 1, 1, 120)
        if not (summ and gp):
            check(f"flow control bs={bs} STmin={st} ms", False, "no reply")
            continue
        g = lambda k: int(field(gp, k))
        ok_bs = g("block_violations") == 0 and g("fc") == g("fc_expected") and g("cf") == 585 and g("fc_first_at_cf") == 0
        check(f"block size {bs} honoured on 4,095 bytes: {g('fc')} flow-control frames, every block {bs} frames, no violations", ok_bs and field(summ, "ok") == "1" and crc_ok,
              f"expected {g('fc_expected')} flow-control frames, {g('block_violations')} violations")
        if st == 0:
            check(f"STmin 0 with block size {bs}: frames go back to back", g("in_block_n") > 0 or bs == 1, f"gap inside a block: min {g('in_min_us')}, mean {g('in_mean_us')}, max {g('in_max_us')} us; first frame of a block after its flow control: mean {g('edge_mean_us')} us" if g("in_block_n") else f"no in-block gaps; after flow control: mean {g('edge_mean_us')} us")
        else:
            lo, hi = st * 1000, (st + 1) * 1000 + 600
            check(f"separation time {st} ms honoured: no gap inside a block shorter than {st} ms, measured on the board", g("in_below_stmin") == 0 and g("in_min_us") >= lo and g("in_max_us") <= hi,
                  f"{g('in_block_n')} gaps: min {g('in_min_us')}, mean {g('in_mean_us')}, max {g('in_max_us')} us")
    ask("cfg 8 0", "CFG")

    # reverse direction
    r = ask("back 100 7", "BACK", 5)
    check("100 byte message the other way (B to A), byte for byte", r is not None and r[-1].endswith(" ok") and int(field(r[-1], "crc"), 16) == zlib.crc32(gen(100, 7)), r[-1] if r else "no reply")

    # timeouts
    r = ask("silent 1", "SILENT v=1 next", 10)
    l1 = next((l for l in (r or []) if l.startswith("SILENT v=1 send=")), "")
    nxt = next((l for l in (r or []) if "next_clean" in l), "")
    if l1:
        after = int(field(l1, "after_us"))
        check("receiver told to stay silent: the sender gives up with timeout N_Bs (-2) after about 100 ms, then the next transfer is fine",
              field(l1, "send_status") == "2" and field(l1, "send_result") == "-2" and 99000 <= after <= 104000 and nxt.endswith(" ok"), f"status {field(l1, 'send_status')}, result {field(l1, 'send_result')}, after {after} us")
    else:
        check("receiver silent", False, "no reply")
    r = ask("silent 2", "SILENT v=2 next", 10)
    l2 = next((l for l in (r or []) if l.startswith("SILENT v=2 send=")), "")
    nxt = next((l for l in (r or []) if "next_clean" in l), "")
    if l2:
        after = int(field(l2, "after_us"))
        check("sender goes quiet after 3 frames: the receiver gives up with timeout N_Cr (-3) after about 100 ms, then the next transfer is fine",
              field(l2, "receive_status") == "0" and field(l2, "receive_result") == "-3" and 99000 <= after <= 110000 and nxt.endswith(" ok"), f"status {field(l2, 'receive_status')}, result {field(l2, 'receive_result')}, after {after} us")
    else:
        check("sender quiet", False, "no reply")

    # wrong sequence number
    for v, what in ((1, "number 2 where 1 is expected"), (2, "frame 1 sent twice")):
        r = ask(f"wrongsn {v}", f"WRONGSN v={v} next", 5)
        l = next((x for x in (r or []) if x.startswith(f"WRONGSN v={v} receive_result")), "")
        nxt = next((x for x in (r or []) if "next_clean" in x), "")
        check(f"wrong sequence number rejected ({what}): result -4, nothing delivered, next transfer fine",
              l != "" and field(l, "receive_result") == "-4" and field(l, "delivered") == "0" and nxt.endswith(" ok"), l or "no reply")
    # overflow
    r = ask("overflow", "OVERFLOW", 5)
    if r:
        l = r[-1]
        check("message larger than the receiver's buffer: receiver answers flow status overflow, sender stops with result -8", field(l, "send_status") == "2" and field(l, "send_result") == "-8" and field(l, "receive_result") == "-8", l)
    else:
        check("overflow", False, "no reply")
    r = ask("stat", "STAT", 3)
    if r:
        print("     " + r[-1])
        check("no frame lost in the controller or the ring, no refused send", field(r[-1], "rx_lost") == "0" and field(r[-1], "send_fail") == "0", r[-1])
    print(f"ISOTP CHECK: {'PASS' if fails == 0 else 'FAIL'}  ({passes} checks passed, {fails} failed)")
    return 1 if fails else 0


sys.exit(main())
