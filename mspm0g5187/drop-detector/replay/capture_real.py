#!/usr/bin/env python3
"""Start one analog-accelerometer record on the LP-MSPM0G5187 (capture/main_analog.c) and save the raw serial bytes.
Usage: capture_real.py --port /dev/cu.usbmodemPROBE0164 --seconds 30 --record 1 --out bench/drops/logs/run1.bin
The bytes are written exactly as received (frames and '$FD' lines); replay_gate.py reads them. No stty, no cat: pyserial only."""
import argparse, sys, time


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--port", required=True); ap.add_argument("--baud", type=int, default=921600)
    ap.add_argument("--seconds", type=int, default=30); ap.add_argument("--record", type=int, default=1); ap.add_argument("--out", required=True)
    a = ap.parse_args(argv)
    if not 1 <= a.seconds <= 60:
        raise SystemExit("seconds must be 1 to 60")
    import serial
    s = serial.Serial(a.port, a.baud, timeout=0.2)
    s.reset_input_buffer()
    s.write(("ANA %d %d\n" % (a.seconds, a.record)).encode())
    buf = bytearray(); end = time.time() + a.seconds + 4.0
    while time.time() < end:
        buf += s.read(4096)
        if b"DDANA DONE" in buf:
            break
    with open(a.out, "wb") as fh:
        fh.write(buf)
    ok = b"DDANA DONE" in buf
    print("%d bytes, %s -> %s" % (len(buf), "done line seen" if ok else "NO done line", a.out))
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
