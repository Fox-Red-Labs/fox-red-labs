#!/usr/bin/env python3
"""Mac side of the fr_jump_to_bsl proof. Holds the board's backchannel serial port open at 115200 and logs the application's console; when the line
"APP calling fr_jump_to_bsl" appears it switches the port to 9600 baud (the ROM bootloader's UART rate), sends the BSL CONNECTION command (0x12) and then
GET_DEVICE_INFO (0x19) a few times, and logs every byte that comes back in hex. Packet: header 0x80, length (2 bytes, little endian) of command plus data,
command, CRC-32 (little endian) of command plus data: polynomial 0xEDB88320, start 0xFFFFFFFF and NO final inversion, so zlib's crc32 xor 0xFFFFFFFF.
  bsl_host.py PORT LOGFILE [SECONDS]      stop with SIGTERM or after SECONDS (default 120)"""
import os, sys, termios, fcntl, time, struct, zlib, select, signal
IOSSIOSPEED = 0x80045402
port, log = sys.argv[1], sys.argv[2]
limit = float(sys.argv[3]) if len(sys.argv) > 3 else 120.0
def setup(fd, baud):
    a = termios.tcgetattr(fd); a[0] = 0; a[1] = 0; a[3] = 0
    a[2] = termios.CS8 | termios.CREAD | termios.CLOCAL
    termios.tcsetattr(fd, termios.TCSANOW, a); fcntl.ioctl(fd, IOSSIOSPEED, struct.pack('i', baud)); termios.tcflush(fd, termios.TCIOFLUSH)
def packet(cmd):
    body = bytes([cmd]); return bytes([0x80]) + struct.pack('<H', len(body)) + body + struct.pack('<I', (zlib.crc32(body) ^ 0xFFFFFFFF) & 0xFFFFFFFF)
def rd(fd, secs):
    out = b''; end = time.time() + secs
    while time.time() < end:
        r, _, _ = select.select([fd], [], [], 0.05)
        if r:
            try: out += os.read(fd, 256)
            except BlockingIOError: pass
    return out
run = True
signal.signal(signal.SIGTERM, lambda *_: globals().__setitem__('run', False))
fd = os.open(port, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK); setup(fd, 115200)
t0 = time.time(); text = b''; sent = False
with open(log, 'a', buffering=1) as lf:
    def w(s): lf.write("[%7.3f] %s\n" % (time.time() - t0, s))
    w("# 115200 8N1 until the application calls fr_jump_to_bsl, then 9600 8N1")
    while run and time.time() - t0 < limit:
        d = rd(fd, 0.2)
        if d and not sent:
            text += d
            for ln in d.decode(errors="replace").splitlines():
                if ln.strip(): w("app: " + ln.strip())
            if b"APP calling fr_jump_to_bsl" in text:
                sent = True; time.sleep(0.5); setup(fd, 9600); w("port set to 9600 baud")
                time.sleep(0.5)
                junk = rd(fd, 0.3)
                if junk: w("bytes at 9600 before any command: " + junk.hex())
                for name, cmd in (("CONNECTION 0x12", 0x12), ("CONNECTION 0x12", 0x12), ("GET_DEVICE_INFO 0x19", 0x19)):
                    p = packet(cmd); os.write(fd, p); w("sent %s: %s" % (name, p.hex()))
                    r = rd(fd, 1.0); w("reply: " + (r.hex() if r else "(none)"))
                w("DONE")
                break
    if not sent: w("the application never called fr_jump_to_bsl")
