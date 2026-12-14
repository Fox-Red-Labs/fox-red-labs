"""Minimal stand-in for pyserial's Serial (open, read, write, reset_input_buffer) over termios, for hosts without pyserial.
Use: PYTHONPATH=host/serial_shim python3 script.py"""
import os, select, termios
class Serial:
    def __init__(self, port, baud=115200, timeout=0.02):
        self.fd = os.open(port, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK); self.timeout = timeout
        a = termios.tcgetattr(self.fd); a[0] = 0; a[1] = 0; a[2] = termios.CS8 | termios.CREAD | termios.CLOCAL; a[3] = 0
        a[4] = a[5] = getattr(termios, "B%d" % baud); termios.tcsetattr(self.fd, termios.TCSANOW, a)
    def read(self, n=1):
        if select.select([self.fd], [], [], self.timeout)[0]:
            try: return os.read(self.fd, n)
            except OSError: return b""
        return b""
    def write(self, b): return os.write(self.fd, b)
    def reset_input_buffer(self): termios.tcflush(self.fd, termios.TCIFLUSH)
    def close(self): os.close(self.fd)
