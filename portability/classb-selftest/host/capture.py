#!/usr/bin/env python3
"""Capture one serial port to a log with host timestamps, holding the port open (a baud set by stty reverts when stty closes it).
  capture.py PORT BAUD LOGFILE [N|O|E] [RAWFILE]   parity N (default), O or E; 8 data bits, 1 stop bit; RAWFILE gets every byte as read. Stop with SIGTERM."""
import os, sys, termios, fcntl, time, struct, select, signal
IOSSIOSPEED = 0x80045402
try:    # on a loaded Mac the reader is starved and the serial driver drops bytes (logs with lines missing their middle, load average 60 on 2026-12-08): ask for the top scheduling class
    import ctypes; ctypes.CDLL(None).pthread_set_qos_class_self_np(0x21, 0)      # QOS_CLASS_USER_INTERACTIVE
except Exception: pass
port, baud, log = sys.argv[1], int(sys.argv[2]), sys.argv[3]
par = sys.argv[4] if len(sys.argv) > 4 else "N"
raw = open(sys.argv[5], "ab", buffering=0) if len(sys.argv) > 5 else None
fd = os.open(port, os.O_RDONLY | os.O_NOCTTY | os.O_NONBLOCK)
a = termios.tcgetattr(fd)
a[0] = 0; a[1] = 0; a[3] = 0
a[2] = termios.CS8 | termios.CREAD | termios.CLOCAL | (termios.PARENB if par in "OE" else 0) | (termios.PARODD if par == "O" else 0)
termios.tcsetattr(fd, termios.TCSANOW, a)
fcntl.ioctl(fd, IOSSIOSPEED, struct.pack('i', baud))
termios.tcflush(fd, termios.TCIFLUSH)
run = True
signal.signal(signal.SIGTERM, lambda *_: globals().__setitem__('run', False))
t0 = time.time(); buf = b''
with open(log, 'ab', buffering=0) as lf:
    lf.write(f"# {baud} 8{par}1, host time\n".encode())
    while run:
        if not select.select([fd], [], [], 0.2)[0]: continue
        try: d = os.read(fd, 4096)
        except BlockingIOError: continue
        buf += d
        if raw: raw.write(d)
        while b"\n" in buf:
            line, buf = buf.split(b"\n", 1)
            lf.write(f"[{time.time() - t0:8.3f}] ".encode() + line.rstrip(b"\r") + b"\n")
    if buf.strip(b"\r\x00 "):      # the last bytes had no line end (a program whose only line is cut short by its own buffer): keep them, or the log says the board was silent
        lf.write(f"[{time.time() - t0:8.3f}] ".encode() + buf.rstrip(b"\r") + b"\n")
