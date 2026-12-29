#!/usr/bin/env python3
"""On the board. CAN-FD internal-loopback throughput with raw SocketCAN (no can-utils needed).
usage: cantest.py IFACE LEN COUNT [brs]   -> one JSON line.
Two sockets: RX and TX. 2026-12-21: the ENOBUFS path reads the RX socket too (it slept before, so the RX socket overflowed
and dropped frames the hardware had received: interface RX = TX packets, 0 dropped). Frames carry a 32-bit sequence; reports frames/s (TX start to last RX), lost, duplicates, bus-load estimate, error counters."""
import socket, struct, sys, time, json, subprocess, select
iface, ln, n = sys.argv[1], int(sys.argv[2]), int(sys.argv[3]); brs = len(sys.argv) > 4
SOL_CAN_RAW, CAN_RAW_FD_FRAMES = 101, 5
def mk():
    s = socket.socket(socket.AF_CAN, socket.SOCK_RAW, socket.CAN_RAW)
    s.setsockopt(SOL_CAN_RAW, CAN_RAW_FD_FRAMES, 1); s.bind((iface,)); return s
rx, tx = mk(), mk(); rx.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 1 << 22)
FMT = "=IBB2x64s"
def frame(i):
    data = struct.pack(">I", i) + bytes((i + k) & 255 for k in range(ln - 4)) if ln >= 4 else bytes(ln)
    return struct.pack(FMT, 0x123, ln, 1 if brs else 0, data.ljust(64, b"\0"))   # flags bit0 = BRS
seen = set(); dup = 0; sent = 0; t0 = time.time(); last_rx = t0
def drain(tmo):
    global dup, last_rx
    while select.select([rx], [], [], tmo)[0]:
        b = rx.recv(72); ident, l, fl, d = struct.unpack(FMT, b[:72].ljust(72, b"\0"))
        if l >= 4:
            i = struct.unpack(">I", d[:4])[0]
            if i in seen: dup += 1
            seen.add(i); last_rx = time.time()
        tmo = min(tmo, 0.05)   # keep reading while frames still arrive (was 0: the final drain stopped with the TX queue still full)
tx.settimeout(2)
for i in range(n):
    try: tx.send(frame(i)); sent += 1
    except OSError as e: drain(0.0005); continue               # ENOBUFS: queue full; read the RX socket while waiting
    if i % 32 == 0: drain(0)
drain(1.0)
dt = last_rx - t0
st = subprocess.run(["ip", "-s", "-d", "link", "show", iface], capture_output=True, text=True).stdout
print(json.dumps({"len": ln, "brs": brs, "sent": sent, "received": len(seen), "lost": sent - len(seen), "dup": dup,
                  "seconds": round(dt, 3), "frames_per_s": round(len(seen) / dt, 1) if dt > 0 else None, "ip_stats": " ".join(st.split())[:600]}))
