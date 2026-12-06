#!/usr/bin/env python3
"""Drives the libcanard image on the LP-MSPM0G3519 over its console and checks it.
   <venv with pyserial>/bin/python3 host/libcanard_test.py --port /dev/cu.usbmodem<probe serial>1 [--hb-seconds 30] [--transfers 500]
For classic CAN (8 byte frames, 1 Mbit/s) and then CAN FD (64 byte frames, 1 Mbit/s and 5 Mbit/s data) it checks:
  heartbeat period on the Mac clock and the uptime field, 500 multi-frame transfers of 300 bytes against the payload this script
  generates itself (CRC-32 of every received transfer, and the board's own byte-for-byte compare), transfer-ID wrap past 31, the raw
  frames of the first transfers (tail bytes, toggle bit, transfer CRC-16 recomputed here), three kinds of corrupted frame rejected,
  one service call each way repeated 40 times, and out-of-memory handling in the library's allocator hook.
Holds the port open for the whole run; prints one line per check and ends LIBCANARD CHECK: PASS or FAIL."""
import argparse, re, statistics, sys, time, zlib
import serial

ap = argparse.ArgumentParser()
ap.add_argument("--port", required=True)
ap.add_argument("--hb-seconds", type=float, default=30.0)
ap.add_argument("--transfers", type=int, default=500)
ap.add_argument("--services", type=int, default=40)
a = ap.parse_args()
s = serial.Serial(a.port, 115200, timeout=0.02)
buf = b""
fails = passes = 0
BIG_LEN = 300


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


def ask(cmd, key, timeout=5.0):
    """Send a command, return all lines up to and including the first starting with key (or None)."""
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
    """Same generator as the firmware: xorshift32, byte = bits 11..18."""
    x = (seed * 2654435761 + 1) & 0xFFFFFFFF
    o = bytearray()
    for _ in range(n):
        x ^= (x << 13) & 0xFFFFFFFF
        x ^= x >> 17
        x ^= (x << 5) & 0xFFFFFFFF
        o.append((x >> 11) & 0xFF)
    return bytes(o)


def crc16_ccitt_false(data):
    c = 0xFFFF
    for b in data:
        c ^= b << 8
        for _ in range(8):
            c = ((c << 1) ^ 0x1021) & 0xFFFF if c & 0x8000 else (c << 1) & 0xFFFF
    return c


def check_raw_frames(frs, expected, tid, mode):
    """frs: list of (can_id, bytes). Recompute what the Cyphal/CAN spec says about the frames of one multi-frame transfer."""
    mtu = 8 if mode == "classic" else 64
    ok = True
    why = ""
    toggle = 1
    body = b""
    for i, (cid, d) in enumerate(frs):
        tail = d[-1]
        sot, eot, tg, t = tail >> 7 & 1, tail >> 6 & 1, tail >> 5 & 1, tail & 31
        if sot != (i == 0) or eot != (i == len(frs) - 1) or tg != toggle or t != tid:
            ok, why = False, f"frame {i} tail {tail:02x}"
        if (cid >> 8) & 0x1FFF != 1001 or cid & 0x7F != 11 or (cid >> 25) & 1:
            ok, why = False, f"frame {i} id {cid:08x}"
        if i < len(frs) - 1 and len(d) != mtu:
            ok, why = False, f"frame {i} length {len(d)}"
        toggle ^= 1
        body += d[:-1]
    crc = int.from_bytes(body[-2:], "big")
    if crc16_ccitt_false(body[:-2]) != crc:
        ok, why = False, "transfer CRC-16 mismatch"
    if body[:BIG_LEN] != expected or any(body[BIG_LEN:-2]):
        ok, why = False, "payload or padding differs"
    return ok, why or f"{len(frs)} frames, transfer CRC-16 0x{crc:04X}"


def run_mode(mode):
    r = ask(f"mode {mode}", "MODE")
    check(f"[{mode}] mode set", r is not None and field(r[-1], "r") == "0", r[-1] if r else "no reply")
    drain(0.2)
    ask("hb 0", "HBPUB")
    ask("hb 1", "HBPUB")
    drain(0.1)
    ask("log 1", "LOG")
    # --- heartbeat on the Mac clock
    hbs = []
    t_end = time.monotonic() + a.hb_seconds
    for now, l in lines(a.hb_seconds + 2):
        m = re.match(r"HB t=(\d+) src=(\d+) tid=(\d+) up=(\d+) health=(\d+) mode=(\d+) vssc=(\d+)", l)
        if m:
            hbs.append((now,) + tuple(int(x) for x in m.groups()))
        if time.monotonic() > t_end:
            break
    ask("log 0", "LOG")
    if len(hbs) >= 3:
        iv = [b[0] - a_[0] for a_, b in zip(hbs, hbs[1:])]
        biv = [b[1] - a_[1] for a_, b in zip(hbs, hbs[1:])]
        mean = statistics.mean(iv)
        check(f"[{mode}] heartbeat period on the Mac clock over {a.hb_seconds:.0f} s", 0.97 <= mean <= 1.03 and len(hbs) >= a.hb_seconds - 2,
              f"{len(hbs)} heartbeats, mean {mean * 1000:.1f} ms (min {min(iv) * 1000:.0f}, max {max(iv) * 1000:.0f}); board timestamps mean {statistics.mean(biv):.1f} ms")
        ups = [h[4] for h in hbs]
        check(f"[{mode}] uptime field increases by one a second", all(y - x == 1 for x, y in zip(ups, ups[1:])), f"{ups[0]}..{ups[-1]}")
        check(f"[{mode}] heartbeat fields: node 11, health 0, mode 0, vssc 0, transfer-ID counts (wraps at 32)",
              all(h[2] == 11 and h[5] == 0 and h[6] == 0 and h[7] == 0 for h in hbs) and all((y[3] - x[3]) % 32 == 1 for x, y in zip(hbs, hbs[1:])),
              f"transfer-IDs {hbs[0][3]}..{hbs[-1][3]}")
    else:
        check(f"[{mode}] heartbeat", False, f"only {len(hbs)} heartbeats")
    ask("hb 0", "HBPUB")
    drain(0.5)
    # --- 500 multi-frame transfers
    n = a.transfers
    s.write(f"mf {n} 1000 1\n".encode())
    rows, raw, sumline = [], [], None
    t0 = time.monotonic()
    for _, l in lines(60 + n * 0.05):
        if l.startswith("F "):
            _, cid, ln, hx = l.split()
            raw.append((int(cid, 16), bytes.fromhex(hx)))
        elif l.startswith("MF "):
            rows.append(l)
        elif l.startswith("MFSUM"):
            sumline = l
            break
    check(f"[{mode}] multi-frame run finished", sumline is not None, f"{len(rows)} lines in {time.monotonic() - t0:.1f} s")
    if sumline:
        mfs = [l for l in rows if re.match(r"MF \d+ tid=", l)]
        good = 0
        tids_ok = True
        prev = None
        for l in mfs:
            i = int(l.split()[1])
            tid, rtid, ln, crc = int(field(l, "tid")), int(field(l, "rtid")), int(field(l, "len")), field(l, "crc")
            exp = gen(BIG_LEN, 1000 + i)
            same = l.endswith(" ok") and ln == BIG_LEN and int(crc, 16) == zlib.crc32(exp) and tid == rtid
            good += same
            if prev is not None and (tid - prev) % 32 != 1:
                tids_ok = False
            prev = tid
        check(f"[{mode}] {n} multi-frame transfers of {BIG_LEN} bytes, byte for byte (board compare and CRC-32 against this script's own payload)", good == n and len(mfs) == n,
              f"{good} of {n}; {sumline.split('mean_us=')[1].split(' frames')[0].replace(' ', ', ')}")
        tidset = {int(field(l, "rtid")) for l in mfs}
        check(f"[{mode}] transfer-ID wrap: received IDs cover 0..31 and each step is +1 modulo 32", tids_ok and tidset == set(range(32)) and n > 64, f"{len(tidset)} distinct IDs over {n} transfers")
        exp0 = gen(BIG_LEN, 1000)
        per = (BIG_LEN + 2 + (7 if mode == "classic" else 63) - 1) // (7 if mode == "classic" else 63)
        if len(raw) >= 2 * per:
            ok0, d0 = check_raw_frames(raw[:per], exp0, int(field(mfs[0], "tid")), mode)
            ok1, d1 = check_raw_frames(raw[per:2 * per], gen(BIG_LEN, 1001), int(field(mfs[1], "tid")), mode)
            check(f"[{mode}] raw frames of 2 transfers: SOT/EOT/toggle/ID, transfer CRC-16 recomputed on the Mac", ok0 and ok1, d0 if ok0 and ok1 else d0 + " / " + d1)
        else:
            check(f"[{mode}] raw frames captured", False, f"{len(raw)} frames, expected {2 * per}")
    # --- services
    r = ask(f"svc {a.services}", "SVCSUM", 30)
    if r:
        l = r[-1]
        check(f"[{mode}] service request/response, both directions, {a.services} calls each, 50 byte request, 100 byte response compared",
              field(l, "ok_ab") == str(a.services) and field(l, "ok_ba") == str(a.services) and field(l, "fail") == "0",
              f"A->B {field(l, 'ok_ab')}, B->A {field(l, 'ok_ba')}, mean round trip {field(l, 'mean_us_ab')} / {field(l, 'mean_us_ba')} us")
    else:
        check(f"[{mode}] service calls", False, "no reply")
    # --- corrupted frames
    for v, what in ((1, "payload bit flipped in frame 2"), (2, "transfer CRC byte flipped in the last frame"), (3, "toggle bit flipped in frame 2")):
        r = ask(f"corrupt {v}", "CORRUPT", 10)
        if r:
            l = r[-1]
            check(f"[{mode}] corrupted frame rejected ({what}), next clean transfer accepted",
                  field(l, "frames_changed") == "1" and field(l, "delivered") == "0" and int(field(l, "d_rx_transfer")) + int(field(l, "d_rx_frame")) >= 1 and field(l, "next_clean_ok") == "1",
                  f"delivered {field(l, 'delivered')}, rx_transfer +{field(l, 'd_rx_transfer')}, rx_frame +{field(l, 'd_rx_frame')}")
        else:
            check(f"[{mode}] corrupt {v}", False, "no reply")
    # --- out of memory
    oom = {}
    for v in (1, 2, 3, 4, 5):
        r = ask(f"oom {v}", "OOM", 15)
        oom[v] = r[-1] if r else ""
    def g(v, k):
        return field(oom[v], k) if oom[v] else None
    check(f"[{mode}] OOM on a frame allocation while publishing: publish refused, error counter +1, nothing sent, no leak, next publish works",
          g(1, "publish_ok") == "0" and g(1, "delivered") == "0" and int(g(1, "d_oom") or 0) >= 1 and g(1, "recovered_or_refused") == "1" and g(1, "transient_after") == "0", oom[1])
    check(f"[{mode}] OOM on a transfer allocation while publishing: same", g(4, "publish_ok") == "0" and int(g(4, "d_oom") or 0) >= 1 and g(4, "recovered_or_refused") == "1" and g(4, "transient_after") == "0", oom[4])
    check(f"[{mode}] OOM on the receive buffer while reassembling: transfer lost, counter +1, no leak, next transfer delivered",
          g(2, "delivered") == "0" and int(g(2, "d_oom") or 0) >= 1 and g(2, "recovered_or_refused") == "1" and g(2, "transient_after") == "0", oom[2])
    check(f"[{mode}] OOM on a receive session (first transfer from a new subject): lost, counter +1, next one delivered",
          g(3, "delivered") == "0" and int(g(3, "d_oom") or 0) >= 1 and g(3, "recovered_or_refused") == "1" and g(3, "transient_after") == "0", oom[3])
    if oom[5]:
        pub, dl, sac = int(g(5, "publish_ok")), int(g(5, "delivered")), int(g(5, "d_tx_sacrifice"))
        check(f"[{mode}] TX queue full (20 transfers into a 64 frame queue): oldest dropped by the library, rest delivered in full, no leak",
              dl + sac == pub and sac > 0 and g(5, "transient_after") == "0", f"{pub} accepted, {dl} delivered, {sac} sacrificed")
    else:
        check(f"[{mode}] TX queue full", False, "no reply")
    r = ask("stat", "NODES", 5)
    if r:
        for l in r:
            if l.startswith(("STAT", "MEM", "ERR", "SVCSTAT")):
                print("     " + l)
        st = [l for l in r if l.startswith("STAT")]
        check(f"[{mode}] no frame lost in the controller or the ring", bool(st) and field(st[0], "rx_lost") == "0", st[0] if st else "")
    ask("hb 1", "HBPUB")


def main():
    drain(0.3)
    boot0 = time.monotonic()
    s.write(b"reboot\n")
    ready = None
    for now, l in lines(8):
        if l.startswith("READY"):
            ready = (now - boot0, l)
            break
    check("boot to READY after a reboot command", ready is not None, f"{ready[1]} ({ready[0] * 1000:.0f} ms on the Mac clock incl. serial)" if ready else "no READY")
    r = ask("ping", "PONG", 2)
    check("console answers", r is not None)
    run_mode("classic")
    run_mode("fd")
    print(f"LIBCANARD CHECK: {'PASS' if fails == 0 else 'FAIL'}  ({passes} checks passed, {fails} failed)")
    return 1 if fails else 0


sys.exit(main())
