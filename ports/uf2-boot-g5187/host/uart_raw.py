#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-3-Clause
"""Count the raw bytes arriving on serial ports for a few seconds: uart_raw.py <seconds> <port> [<port> ...] (115200 8N1)."""
import os, select, sys, termios, time
secs = float(sys.argv[1]); fds = {}
for p in sys.argv[2:]:
    fd = os.open(p, os.O_RDONLY | os.O_NOCTTY | os.O_NONBLOCK); a = termios.tcgetattr(fd)
    a[0] = 0; a[1] = 0; a[2] = termios.CS8 | termios.CREAD | termios.CLOCAL; a[3] = 0; a[4] = a[5] = termios.B115200
    a[6][termios.VMIN] = 0; a[6][termios.VTIME] = 0; termios.tcsetattr(fd, termios.TCSANOW, a); fds[fd] = p
t = time.time(); got = {p: b"" for p in fds.values()}
while time.time() - t < secs:
    r, _, _ = select.select(list(fds), [], [], 0.1)
    for fd in r: got[fds[fd]] += os.read(fd, 256)
for p, v in got.items(): print(p, len(v), v[:70])
