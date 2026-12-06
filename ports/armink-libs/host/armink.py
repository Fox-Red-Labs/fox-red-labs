"""Shared helpers for the armink test scripts: the console port, TI's OpenOCD (for a chip reset), and number parsing.
Holds the probe's serial port open in this process (never stty then cat)."""
import os, re, select, socket, subprocess, sys, termios, time

BOARD = os.environ.get("ARMINK_BOARD", "cc2340r5")      # "g3519" selects the LP-MSPM0G3519 (xPack OpenOCD, MSPM0 target file)
SERIAL = os.environ.get("FRL_PROBE")
if not SERIAL:
    sys.exit("Set FRL_PROBE to your debug probe's serial number (TI_OCD or OCD name the OpenOCD folder if it is not at the default).")
OCD_DIR = os.path.expanduser(os.environ.get("TI_OCD", "~/ti/ti-openocd"))

class Console:
    def __init__(self, serial=SERIAL):
        self.fd = os.open(f"/dev/cu.usbmodem{serial}1", os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
        a = termios.tcgetattr(self.fd)
        a[0] = 0; a[1] = 0; a[2] = termios.CS8 | termios.CREAD | termios.CLOCAL; a[3] = 0
        a[4] = a[5] = termios.B115200
        termios.tcsetattr(self.fd, termios.TCSANOW, a)
        self.buf = b""; self.lost = 0; self.lost_log = []
    def read_some(self, t=0.05):
        if select.select([self.fd], [], [], t)[0]:
            try:
                d = os.read(self.fd, 4096)
            except OSError:
                return b""
            self.buf += d
            return d
        return b""
    def flush(self):
        termios.tcflush(self.fd, termios.TCIFLUSH); self.buf = b""
        while self.read_some(0.05): pass
        self.buf = b""
    def wait(self, pat, timeout=10.0):
        """Read until regex pat matches in the text received so far; return the match or None."""
        t0 = time.time(); rx = re.compile(pat)
        while time.time() - t0 < timeout:
            m = rx.search(self.buf.decode("latin1"))
            if m: return m
            self.read_some(0.05)
        m = rx.search(self.buf.decode("latin1"))
        return m
    def send(self, line):
        for ch in line.encode() + b"\r":
            os.write(self.fd, bytes([ch])); time.sleep(0.002)
    def sync(self, tries=5):
        """After a reset the shell prints its prompt before it takes input reliably. Send an empty line until a fresh prompt comes back,
        so the next real command is not typed into a console that drops it. Counts the empty lines that went unanswered."""
        for _ in range(tries):
            self.buf = b""; os.write(self.fd, b"\r")
            if self.wait(r"letter:/\$ ", 1.0): return True
            self.lost += 1
        return False
    def cmd(self, line, pat, timeout=30.0, tries=4):
        """Send a shell command and wait for a result line matching pat. Returns (match or None, text).
        The shell echoes what it receives. If the echo of the whole command does not come back within 1 s, or the shell answers
        'Command not Found', characters were lost on the way in: clear the line with an empty one and send the command again.
        Each such repeat is counted in self.lost and printed by the caller. The result is always judged on the pattern, never on the echo."""
        for k in range(tries):
            self.buf = b""
            self.send(line)
            t0 = time.time()
            while time.time() - t0 < 1.0 and line not in self.buf.decode("latin1"): self.read_some(0.02)
            txt = self.buf.decode("latin1")
            if line in txt and "Command not Found" not in txt:
                m = self.wait(pat, timeout)
                return m, self.buf.decode("latin1")
            self.lost += 1; self.lost_log.append((line, txt[-60:]))
            self.buf = b""; os.write(self.fd, b"\r"); self.wait(r"letter:/\$ ", 1.0); time.sleep(0.1)
        return None, self.buf.decode("latin1")
    def close(self):
        os.close(self.fd)

class Ocd:
    """TI's OpenOCD kept running with its telnet port, so a reset is one command."""
    def __init__(self, serial=SERIAL, port=4455):
        if BOARD == "g3519":
            xp = os.path.expanduser(os.environ.get("OCD", "~/xpack-openocd-0.12.0-7"))
            args = [f"{xp}/bin/openocd", "-s", f"{xp}/openocd/scripts", "-c", "gdb_port disabled", "-c", "tcl_port disabled",
                    "-f", "interface/xds110.cfg", "-c", f"adapter serial {serial}", "-c", "adapter speed 2500",
                    "-f", "target/ti_mspm0.cfg", "-c", f"telnet_port {port}", "-c", "reset_config srst_only srst_push_pull", "-c", "init"]
        else:
          args = [f"{OCD_DIR}/bin/openocd", "-s", f"{OCD_DIR}/share/openocd/scripts", "-c", "gdb_port disabled", "-c", "tcl_port disabled",
                "-c", f"telnet_port {port}", "-c", f"adapter serial {serial}", "-f", "interface/xds110.cfg", "-c", "adapter speed 4000",
                "-f", "target/ti_cc23xx.cfg", "-c", "init", "-c", "poll off"]
        self.p = subprocess.Popen(args, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        for _ in range(150):
            try:
                self.s = socket.create_connection(("127.0.0.1", port), timeout=5); break
            except OSError:
                time.sleep(0.1)
        else:
            raise SystemExit("OpenOCD telnet port did not open")
        time.sleep(0.5); self.s.settimeout(3); self.s.recv(4096)
    def run(self, c, t=5.0):
        self.s.sendall(c.encode() + b"\n"); time.sleep(t)
        try: return self.s.recv(8192).decode("latin1")
        except socket.timeout: return ""
    def reset(self):
        """Pulse nRST through the probe (assert, 5 ms, release); the chip restarts the program from its flash."""
        self.s.sendall(b"adapter assert srst\nsleep 5\nadapter deassert srst\n" if BOARD != "g3519" else b"adapter assert srst\nadapter deassert srst\n")
    def close(self):
        try: self.s.sendall(b"cc23xx dormant\nshutdown\n" if BOARD != "g3519" else b"shutdown\n")
        except OSError: pass
        try: self.p.wait(8)
        except subprocess.TimeoutExpired: self.p.kill()

def kv(line):
    """'KEY a=1 b=2' -> dict of ints/strings"""
    d = {}
    for k, v in re.findall(r"(\w+)=(-?\w+)", line):
        d[k] = int(v) if re.fullmatch(r"-?\d+", v) else v
    return d
