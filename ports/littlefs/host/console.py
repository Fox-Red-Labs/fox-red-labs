#!/usr/bin/env python3
"""Hold the probe's serial port open (pure standard library, macOS) and print what the board says.
Never run `stty -f` and then `cat` on macOS: the port closes between the two and drops the first bytes."""
import os, sys, time, glob, termios, select

def port(serial_no=None):
    serial_no = serial_no or os.environ.get("FRL_PROBE") or sys.exit("give the probe serial: FRL_PROBE=<serial> (xdsdfu -e lists it)")
    p = sorted(glob.glob(f"/dev/cu.usbmodem{serial_no}1*"))
    if not p:
        sys.exit(f"no /dev/cu.usbmodem{serial_no}1* port")
    return p[0]

def open_port(path=None, baud=115200):
    fd = os.open(path or port(), os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
    a = termios.tcgetattr(fd)
    a[0] = 0; a[1] = 0; a[3] = 0                      # iflag, oflag, lflag: raw
    a[2] = termios.CS8 | termios.CREAD | termios.CLOCAL
    a[4] = a[5] = getattr(termios, f"B{baud}")
    a[6][termios.VMIN] = 0; a[6][termios.VTIME] = 0
    termios.tcsetattr(fd, termios.TCSANOW, a)
    return fd

def read_some(fd, timeout):
    r, _, _ = select.select([fd], [], [], timeout)
    return os.read(fd, 4096) if r else b""

if __name__ == "__main__":
    secs = float(sys.argv[1]) if len(sys.argv) > 1 else 5
    fd = open_port()
    end = time.time() + secs
    while time.time() < end:
        d = read_some(fd, 0.2)
        if d:
            sys.stdout.write(d.decode("latin1")); sys.stdout.flush()
