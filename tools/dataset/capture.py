#!/usr/bin/env python3
"""Record labeled sensor data from a LaunchPad development kit's USB serial port into a CSV file.

The board prints one line per sample, "t_ms,ax,ay,az,..." at a fixed rate (the format is in
portability/dataset-stream/core/ds_stream.h). While it records, press a key to say what you are
doing; every line after the key press gets that label, until you press another key.

  python3 capture.py --serial <your-probe-serial> --keys i=idle,s=shake,c=circle --out shake-1.csv
  python3 capture.py --port /dev/cu.usbmodem<your-port> --keys o=off,w=wash,p=spin --out washer.csv

Keys while recording: a class key sets the label, space sets "none" (rows kept, ignored later),
q stops. It prints the measured sample rate and the rows per class when it stops.

Replay (no board, used by the host test): --replay FILE reads the board's lines from a saved log;
--keys-file FILE gives "<line number> <key>" pairs instead of key presses.

Needs pyserial 3.5 for a live port (pip install pyserial==3.5); replay needs only the standard library.
"""
import argparse
import os
import select
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import dslib  # noqa: E402


def parse_keys(spec):
    keys = {}
    for item in spec.split(","):
        k, _, name = item.partition("=")
        if len(k) != 1 or not name or not name.replace("_", "").isalnum() or k in (" ", "q"):
            raise SystemExit(f"bad --keys item {item!r}: use one letter, =, a name of letters, digits or _ (q and space are taken)")
        keys[k] = name
    return keys


class Recorder:
    def __init__(self, out, keys, quiet=False):
        self.out = out
        self.keys = keys
        self.quiet = quiet
        self.label = dslib.NONE
        self.names = None
        self.nch = None
        self.rows = 0
        self.t = []
        self.per_class = {}
        self.bad = 0
        self.comments = []
        self.overruns = 0
        self.f = None

    def key(self, k):
        if k == " ":
            self.label = dslib.NONE
        elif k in self.keys:
            self.label = self.keys[k]
        else:
            return False
        if not self.quiet:
            sys.stderr.write(f"\n[label] {self.label}\n")
        return True

    def line(self, text):
        kind, val = dslib.parse_line(text, self.nch)
        if kind == "comment":
            self.comments.append(val)
            if val.startswith("# overrun"):
                try:
                    self.overruns += int(val.split()[-1])
                except ValueError:
                    pass
            return
        if kind == "header":
            if self.names is None:
                self.names = val[1:]
                self.nch = len(self.names)
            return
        if kind == "bad":
            self.bad += 1
            return
        if self.nch is None:                      # no header seen: name the columns ch1..chN
            self.nch = len(val) - 1
            self.names = [f"ch{i + 1}" for i in range(self.nch)]
        if self.f is None:
            self.f = open(self.out, "w")
            self.f.write(",".join(["t_ms"] + self.names + ["label"]) + "\n")
        self.f.write(",".join(str(v) for v in val) + "," + self.label + "\n")
        self.rows += 1
        self.t.append(val[0])
        self.per_class[self.label] = self.per_class.get(self.label, 0) + 1

    def close(self):
        if self.f:
            self.f.close()

    def summary(self, wall_s=None):
        st = dslib.rate_stats(self.t)
        lines = [f"wrote {self.rows} rows to {self.out}" if self.rows else "no data rows received; nothing written"]
        if st["rate_hz"]:
            lines.append(f"board clock: {st['rate_hz']:.2f} Hz (median step {st['median_dt_ms']:g} ms), "
                         f"{st['span_s']:.2f} s, largest step off the median {st['jitter_ms']:g} ms")
            lines.append(f"gaps: {st['gaps']} ({st['missing']} samples missing); board reported {self.overruns} skipped; "
                         f"time resets: {st['resets']}; unreadable lines: {self.bad}")
        if wall_s:
            lines.append(f"Mac clock: {self.rows / wall_s:.2f} rows per second over {wall_s:.1f} s")
        for c in sorted(self.per_class):
            lines.append(f"  {c:<12} {self.per_class[c]:>7} rows  {self.per_class[c] / (st['rate_hz'] or 1):7.1f} s")
        return "\n".join(lines)


def replay(args, rec):
    keyat = {}
    if args.keys_file:
        for ln in open(args.keys_file):
            if ln.strip() and not ln.startswith("#"):
                n, k = ln.rstrip("\n").split(" ", 1)
                keyat[int(n)] = k if k else " "
    with open(args.replay, errors="replace") as f:
        for i, text in enumerate(f):
            if i in keyat:
                rec.key(keyat[i])
            rec.line(text)
    return None


def live(args, rec):
    try:
        import serial  # pyserial
    except ImportError:
        raise SystemExit("pyserial is not installed: python3 -m pip install pyserial==3.5 (a venv is fine)")
    import termios
    import tty
    port = args.port or f"/dev/cu.usbmodem{args.serial}1"
    ser = serial.Serial(port, args.baud, timeout=0)
    ser.reset_input_buffer()
    fd = sys.stdin.fileno()
    interactive = os.isatty(fd)
    if interactive:
        old = termios.tcgetattr(fd)
        tty.setcbreak(fd)                         # key presses arrive one at a time, not after Return
    else:
        sys.stderr.write("stdin is not a terminal: no key presses, every row is labeled none; stop with --seconds\n")
    t0 = time.time()
    last_status = 0.0
    buf = b""
    first = True                                  # the first chunk may start mid-line: drop up to its newline
    keys = ", ".join(f"{k}={v}" for k, v in rec.keys.items())
    sys.stderr.write(f"recording from {port} at {args.baud} baud. keys: {keys}, space=none, q=stop\n")
    try:
        while True:
            r, _, _ = select.select(([fd] if interactive else []) + [ser.fileno()], [], [], 0.05)
            if fd in r:
                k = os.read(fd, 1).decode(errors="ignore")
                if k == "q":
                    break
                rec.key(k)
            if ser.fileno() in r:
                buf += ser.read(4096)
                if first and b"\n" in buf:
                    buf = buf.split(b"\n", 1)[1]
                    first = False
                while not first and b"\n" in buf:
                    raw, buf = buf.split(b"\n", 1)
                    rec.line(raw.decode(errors="replace"))
            now = time.time() - t0
            if now - last_status >= 1.0 and not rec.quiet:
                st = dslib.rate_stats(rec.t[-500:])
                rate = f"{st['rate_hz']:.1f} Hz" if st["rate_hz"] else "-"
                sys.stderr.write(f"\r{now:6.1f} s  label={rec.label:<10} rows={rec.rows:<7} rate={rate:<9} bad={rec.bad}   ")
                last_status = now
            if args.seconds and now >= args.seconds:
                break
    finally:
        if interactive:
            termios.tcsetattr(fd, termios.TCSADRAIN, old)
        ser.close()
    sys.stderr.write("\n")
    return time.time() - t0


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    src = ap.add_mutually_exclusive_group(required=True)
    src.add_argument("--serial", help="debug probe serial number; the port is /dev/cu.usbmodem<serial>1")
    src.add_argument("--port", help="serial port path")
    src.add_argument("--replay", help="read lines from this saved log instead of a port")
    ap.add_argument("--baud", type=int, default=115200)
    ap.add_argument("--keys", required=True, help="class keys, for example i=idle,s=shake,c=circle")
    ap.add_argument("--out", required=True, help="CSV file to write")
    ap.add_argument("--seconds", type=float, default=0, help="stop after this many seconds (0: until q)")
    ap.add_argument("--keys-file", help="replay only: lines of '<line number> <key>'")
    ap.add_argument("--quiet", action="store_true")
    args = ap.parse_args(argv)
    rec = Recorder(args.out, parse_keys(args.keys), args.quiet)
    try:
        wall = replay(args, rec) if args.replay else live(args, rec)
    finally:
        rec.close()
    print(rec.summary(wall))
    return 0 if rec.rows else 1


if __name__ == "__main__":
    sys.exit(main())
