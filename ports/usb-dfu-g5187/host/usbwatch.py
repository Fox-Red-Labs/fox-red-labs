#!/usr/bin/env python3
"""Show the board's USB identity and the backchannel serial output.

  usbwatch.py ids                      print the USB devices with vendor id 0xCAFE (product id, product, serial)
  usbwatch.py wait <pid> [seconds]     wait until a 0xCAFE device with that product id (hex) appears; print the time taken
  usbwatch.py uart <port> [seconds]    hold the serial port open and print each line with its time (115200 8N1)
"""
import os, re, subprocess, sys, termios, time, select

def devices():
    out = subprocess.run(["ioreg", "-p", "IOUSB", "-l", "-w0"], capture_output=True, text=True).stdout
    devs, cur = [], None
    for line in out.splitlines():
        if "+-o " in line:
            cur = {}; devs.append(cur)
        if cur is None: continue
        m = re.search(r'"(idVendor|idProduct)" = (\d+)', line)
        if m: cur[m.group(1)] = int(m.group(2))
        m = re.search(r'"(USB Product Name|USB Serial Number)" = "([^"]*)"', line)
        if m: cur[m.group(1)] = m.group(2)
    return [d for d in devs if d.get("idVendor") == 0xCAFE]

def uart(port, secs):
    fd = os.open(port, os.O_RDONLY | os.O_NOCTTY | os.O_NONBLOCK)
    a = termios.tcgetattr(fd)
    a[0] = 0; a[1] = 0; a[2] = termios.CS8 | termios.CREAD | termios.CLOCAL; a[3] = 0
    a[4] = a[5] = termios.B115200; a[6][termios.VMIN] = 0; a[6][termios.VTIME] = 0
    termios.tcsetattr(fd, termios.TCSANOW, a)
    t0 = time.monotonic(); buf = b""
    while time.monotonic() - t0 < secs:
        r, _, _ = select.select([fd], [], [], 0.1)
        if r:
            buf += os.read(fd, 256)
            while b"\n" in buf:
                l, buf = buf.split(b"\n", 1)
                print("%6.2f s  %s" % (time.monotonic() - t0, l.decode("ascii", "replace").rstrip()), flush=True)
    os.close(fd)

if sys.argv[1] == "ids":
    for d in devices(): print("vid 0x%04x pid 0x%04x product %r serial %r" % (d["idVendor"], d["idProduct"], d.get("USB Product Name"), d.get("USB Serial Number")))
elif sys.argv[1] == "wait":
    pid = int(sys.argv[2], 16); lim = float(sys.argv[3]) if len(sys.argv) > 3 else 5
    t0 = time.monotonic()
    while time.monotonic() - t0 < lim:
        if any(d.get("idProduct") == pid for d in devices()):
            print("pid 0x%04x appeared after %.2f s" % (pid, time.monotonic() - t0)); sys.exit(0)
        time.sleep(0.025)
    print("pid 0x%04x did not appear within %.1f s" % (pid, lim)); sys.exit(1)
elif sys.argv[1] == "uart":
    uart(sys.argv[2], float(sys.argv[3]) if len(sys.argv) > 3 else 5)
