"""Hold a probe's serial port open for N seconds and write what it prints. python3 -I host/cap.py <serial> <seconds> <outfile>"""
import os, sys, termios, time, select
fd = os.open(f'/dev/cu.usbmodem{sys.argv[1]}1', os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
a = termios.tcgetattr(fd); a[0] = 0; a[1] = 0; a[2] = termios.CS8 | termios.CREAD | termios.CLOCAL; a[3] = 0
a[4] = a[5] = termios.B115200; termios.tcsetattr(fd, termios.TCSANOW, a)
t = time.time(); b = b''
while time.time() - t < float(sys.argv[2]):
    if select.select([fd], [], [], 0.3)[0]:
        try: b += os.read(fd, 4096)
        except OSError: pass
open(sys.argv[3], 'wb').write(b); print(len(b), 'bytes')
