"""A VT100 terminal for the host proof scripts: one process holds the serial port, answers Kilo's cursor-position queries,
keeps an 80 by 24 screen rebuilt from the escape sequences the board sends, and splits out the board's debug replies
(a 0x00 byte, a letter, text, a newline). No pyserial and no pyte: termios and a small emulator."""
import fcntl, os, select, struct, termios, time

PORT = os.environ.get("CONSOLE_PORT") or "/dev/cu.usbmodem%s1" % os.environ.get("PROBE_SERIAL", "<probe serial>")   # the probe's first serial port; set PROBE_SERIAL or CONSOLE_PORT
ROWS, COLS = 24, 80


class Screen:
    """Rows of text as an 80 by 24 VT100 would show them, for the escape sequences Kilo sends (cursor moves, line erase, colours, cursor show/hide)."""
    def __init__(self, reply):
        self.reply = reply; self.rows = [[" "] * COLS for _ in range(ROWS)]; self.r = 0; self.c = 0
        self.refreshes = 0; self.state = 0; self.params = ""; self.inv = [[False] * COLS for _ in range(ROWS)]; self.rev = False; self.bytes = 0

    def text(self):
        return ["".join(r).rstrip() for r in self.rows]

    def feed(self, data):
        for b in data:
            self.bytes += 1
            ch = chr(b)
            if self.state == 0:
                if b == 0x1B: self.state = 1
                elif ch == "\r": self.c = 0
                elif ch == "\n": self.r = min(self.r + 1, ROWS - 1)
                elif ch == "\b": self.c = max(self.c - 1, 0)
                elif b >= 0x20:
                    if self.c < COLS:
                        self.rows[self.r][self.c] = ch; self.inv[self.r][self.c] = self.rev; self.c += 1
            elif self.state == 1:
                if ch == "[": self.state = 2; self.params = ""
                else: self.state = 0
            else:
                if ch.isdigit() or ch in ";?": self.params += ch; continue
                self.state = 0; self.csi(ch)

    def csi(self, f):
        p = self.params; nums = [int(x) if x.isdigit() else 0 for x in p.lstrip("?").split(";")] if p else []
        n = nums[0] if nums and nums[0] else 1
        if f == "H": self.r = min(max((nums[0] if nums and nums[0] else 1) - 1, 0), ROWS - 1); self.c = min(max((nums[1] if len(nums) > 1 and nums[1] else 1) - 1, 0), COLS - 1)
        elif f == "A": self.r = max(self.r - n, 0)
        elif f == "B": self.r = min(self.r + n, ROWS - 1)
        elif f == "C": self.c = min(self.c + n, COLS - 1)
        elif f == "D": self.c = max(self.c - n, 0)
        elif f == "K":
            m = nums[0] if nums else 0
            lo, hi = (self.c, COLS) if m == 0 else (0, self.c + 1) if m == 1 else (0, COLS)
            for k in range(lo, hi): self.rows[self.r][k] = " "; self.inv[self.r][k] = False
        elif f == "J":
            for r in range(ROWS):
                for k in range(COLS): self.rows[r][k] = " "
        elif f == "m": self.rev = 7 in nums and not (0 in nums and nums.index(0) > nums.index(7)) if nums else False
        elif f == "n" and nums == [6]: self.reply("\x1b[%d;%dR" % (self.r + 1, self.c + 1))
        elif f == "h" and p == "?25": self.refreshes += 1          # Kilo ends every redraw by showing the cursor


class Term:
    def __init__(self, baud=115200, port=PORT):
        self.fd = os.open(port, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
        a = termios.tcgetattr(self.fd); a[0] = 0; a[1] = 0; a[2] = termios.CS8 | termios.CREAD | termios.CLOCAL; a[3] = 0
        termios.tcsetattr(self.fd, termios.TCSANOW, a); fcntl.ioctl(self.fd, 0x80045402, struct.pack("i", baud))
        self.baud = baud; self.screen = Screen(self.write); self.raw = bytearray(); self.cmdq = []; self._cmd = None; self.log = []; self.fault = False

    def write(self, data):
        if isinstance(data, str): data = data.encode("latin1")
        while data:
            try: n = os.write(self.fd, data[:64])
            except BlockingIOError: self.pump(0.01); continue      # the port's buffer is full: keep reading, then write again
            data = data[n:]; time.sleep(0.0002)

    def pump(self, wait=0.05):
        """Read what the board sent; feed screen bytes to the emulator and collect debug replies."""
        if not select.select([self.fd], [], [], wait)[0]: return False
        try: d = os.read(self.fd, 8192)
        except BlockingIOError: return False
        self.fault = self.fault or b"HARDFAULT" in (bytes(self.raw[-12:]) + d)
        self.raw = bytearray((bytes(self.raw) + d)[-64:])
        scr = bytearray()
        for b in d:
            if self._cmd is not None:
                if b == 0x0A: self.cmdq.append(bytes(self._cmd).decode("latin1")); self._cmd = None
                else: self._cmd.append(b)
            elif b == 0: scr_flush = None; self._cmd = bytearray()
            else: scr.append(b)
        # a debug reply never interleaves with a redraw, so feeding the screen bytes after the split is safe
        if scr: self.screen.feed(bytes(scr))
        return True

    def wait_refresh(self, n, timeout=20):
        """Wait until the screen has completed n more redraws than it had when this was called."""
        goal = self.screen.refreshes + n; end = time.monotonic() + timeout
        while self.screen.refreshes < goal:
            if time.monotonic() > end: raise TimeoutError("redraw %d of %d did not arrive; screen:\n%s" % (self.screen.refreshes, goal, "\n".join(self.screen.text())))
            self.pump(0.1)

    def key(self, k):
        """Send one key (a string of its bytes) and wait for the one redraw it causes."""
        g = self.screen.refreshes + 1; self.write(k); self.wait_refresh(1) if self.screen.refreshes < g else None

    def keys(self, seq, batch=1):
        """Send a list of keys, batch at a time, waiting for as many redraws as keys."""
        for i in range(0, len(seq), batch):
            chunk = seq[i:i + batch]; g = self.screen.refreshes
            self.write("".join(chunk)); end = time.monotonic() + 60 + 2 * len(chunk)
            while self.screen.refreshes < g + len(chunk):
                if time.monotonic() > end: raise TimeoutError("keys not drawn: %d of %d\n%s" % (self.screen.refreshes - g, len(chunk), "\n".join(self.screen.text())))
                self.pump(0.1)

    def command(self, cmd, timeout=10, data=""):
        """Send a debug command (0x00, letter, data, newline) and return the board's reply line (without the leading letter)."""
        self.cmdq.clear(); self.write("\x00" + cmd + data + "\n"); end = time.monotonic() + timeout
        while not self.cmdq:
            if time.monotonic() > end: raise TimeoutError("no reply to debug command %r" % cmd)
            self.pump(0.1)
        r = self.cmdq.pop(0); assert r[0] == cmd, (cmd, r[:40]); return r[1:].strip()

    def settle(self, quiet=0.3):
        t = time.monotonic()
        while time.monotonic() - t < quiet:
            if self.pump(0.05): t = time.monotonic()
