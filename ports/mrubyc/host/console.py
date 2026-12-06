"""Serial console held open by one process (termios, no pyserial), shared by the mruby/c host scripts."""
import fcntl, os, re, select, struct, termios, time

PORT = os.environ.get("CONSOLE_PORT") or "/dev/cu.usbmodem%s1" % os.environ.get("PROBE_SERIAL", "<probe serial>")   # the probe's first serial port; set PROBE_SERIAL or CONSOLE_PORT


class Console:
    def __init__(self, port=PORT):
        self.fd = os.open(port, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
        a = termios.tcgetattr(self.fd); a[0] = 0; a[1] = 0; a[2] = termios.CS8 | termios.CREAD | termios.CLOCAL; a[3] = 0
        termios.tcsetattr(self.fd, termios.TCSANOW, a); fcntl.ioctl(self.fd, 0x80045402, struct.pack("i", 115200))
        self.buf = b""

    def _fill(self, wait):
        if select.select([self.fd], [], [], wait)[0]:
            try:
                self.buf += os.read(self.fd, 4096)
            except BlockingIOError:
                pass

    def write(self, data):
        if isinstance(data, str):
            data = data.encode("latin1")
        while data:                                     # write in small pieces: the board polls its UART
            try:
                n = os.write(self.fd, data[:64]); data = data[n:]
            except BlockingIOError:
                select.select([], [self.fd], [], 0.5)
            time.sleep(0.0001)

    def until(self, pat, timeout=30):
        """Read until the byte pattern (or compiled regex) appears; returns the bytes up to and including it."""
        end = time.monotonic() + timeout
        rx = pat if hasattr(pat, "search") else re.compile(re.escape(pat))
        while True:
            m = rx.search(self.buf)
            if m:
                out, self.buf = self.buf[:m.end()], self.buf[m.end():]
                return out
            if time.monotonic() > end:
                raise TimeoutError("did not see %r; got %r" % (pat, self.buf[-300:]))
            self._fill(0.2)

    def drain(self, quiet=0.3):
        t = time.monotonic(); out = b""
        while time.monotonic() - t < quiet:
            self._fill(0.05)
            if self.buf:
                out += self.buf; self.buf = b""; t = time.monotonic()
        return out
