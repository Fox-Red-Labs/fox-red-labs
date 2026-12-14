#!/usr/bin/env python3
"""Capture a console port to a log with host timestamps, and answer the self-test's prompts: after a "T6 PROMPT" line it sends ABCDEFGH, after "T7 PROMPT" 12345678.
  host_echo.py PORT BAUD LOGFILE      Holds the port open; stop with SIGTERM."""
import os, sys, termios, fcntl, time, struct, select, signal
IOSSIOSPEED = 0x80045402
port, baud, log = sys.argv[1], int(sys.argv[2]), sys.argv[3]
fd = os.open(port, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
a = termios.tcgetattr(fd); a[0] = 0; a[1] = 0; a[3] = 0
par = os.environ.get('PARITY', 'N')
a[2] = termios.CS8 | termios.CREAD | termios.CLOCAL | (termios.PARENB if par in 'OE' else 0) | (termios.PARODD if par == 'O' else 0)
termios.tcsetattr(fd, termios.TCSANOW, a); fcntl.ioctl(fd, IOSSIOSPEED, struct.pack('i', baud)); termios.tcflush(fd, termios.TCIOFLUSH)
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
        while b"\n" in buf:
            line, buf = buf.split(b"\n", 1); line = line.rstrip(b"\r")
            lf.write(f"[{time.time() - t0:8.3f}] ".encode() + line + b"\n")
            if line.startswith(b"T6 PROMPT"): time.sleep(0.3); os.write(fd, b"ABCDEFGH")
            if line.startswith(b"T7 PROMPT"): time.sleep(0.3); os.write(fd, b"12345678")
