#!/usr/bin/env python3
"""Load an image into the LP-AM243x (XDS110 probe) with DSLite and capture UART0 (115200 8N1).
The port is opened BEFORE the load: the SDK console prints once at start, and a port opened later sees nothing.
Needs pyserial (e.g. ~/.venvs/csi/bin/python). Library:  run(image, done_regex, wait_s) -> (text, load_s, lines_with_times)
CLI:  capload.py <image.out> <done_regex> <wait_s> [log]"""
import os, re, subprocess, sys, threading, time
import serial
HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, "..", ".."))

def _probe():
    """FRL_PROBE (older name AM243X_SERIAL), else this bench's own probe from tools/frl/labprobe.py, else none."""
    p = os.environ.get("FRL_PROBE") or os.environ.get("AM243X_SERIAL")
    if p: return p
    return subprocess.run([sys.executable, os.path.join(REPO, "tools", "frl", "labprobe.py"), "am243x"], capture_output=True, text=True).stdout.strip()

def _ccxml():
    """FRL_CCXML (older name AM243X_CCXML) as it is, else the template tools/frl/ccxml/am243x_xds110.ccxml filled with the probe serial into a temp file."""
    c = os.environ.get("FRL_CCXML") or os.environ.get("AM243X_CCXML")
    if c: return c
    p = _probe()
    if not p: sys.exit("set FRL_PROBE=<probe serial> or FRL_CCXML=<connection file>")
    import tempfile
    out = os.path.join(tempfile.mkdtemp(prefix="frl-am243x-"), "%s.ccxml" % p)   # private folder, not a predictable name
    with open(os.path.join(REPO, "tools", "frl", "ccxml", "am243x_xds110.ccxml")) as f: t = f.read()
    with open(out, "w") as f: f.write(t.replace("{SERIAL}", p))
    return out

def _dslite():
    r = subprocess.run([sys.executable, os.path.join(REPO, "tools", "frl", "toolpath.py"), "dslite"], capture_output=True, text=True)
    if r.returncode: sys.exit(r.stderr.strip() or "DSLite not found")
    return r.stdout.strip()

def _port():
    """FRL_PORT (older name AM243X_PORT), else the probe's second serial port derived from its serial."""
    p = os.environ.get("FRL_PORT") or os.environ.get("AM243X_PORT")
    if p: return p
    s = _probe()
    if not s: sys.exit("set FRL_PORT=<console port> or FRL_PROBE=<probe serial>")
    return "/dev/cu.usbmodem%s1" % s  # UNVERIFIED: which of the XDS110's two ports is MAIN UART0 is read off the board at first power-up

def run(image, done_regex, wait_s, baud=115200, load_timeout=120, drain=0.0):
    """drain > 0: read and discard for that long before the load. The XDS110 holds what the previous program printed
    while the port was closed and delivers it on open; without a drain it is counted as this program's output."""
    DSLITE, CCXML, PORT = _dslite(), _ccxml(), _port()
    pat = re.compile(done_regex.encode()); buf = bytearray(); ev = []; stop = [False]; t0 = time.time()
    def rd():
        s = serial.Serial(PORT, baud, timeout=0.2)
        while not stop[0]:
            d = s.read(4096)
            if d: buf.extend(d); ev.append((time.time() - t0, len(d)))
        s.close()
    th = threading.Thread(target=rd); th.start(); time.sleep(0.5)
    if drain > 0:
        time.sleep(drain); del buf[:]; del ev[:]
    r = subprocess.run([DSLITE, "load", "-c", CCXML, "-n", os.environ.get("AM243X_CORE", "0"), "-t", str(load_timeout), image], capture_output=True, text=True, timeout=load_timeout + 60)
    tl = time.time() - t0
    ok = r.returncode == 0 and "Success" in r.stdout
    end = time.time() + wait_s
    while time.time() < end and not pat.search(bytes(buf)): time.sleep(0.2)
    stop[0] = True; th.join()
    lines = []; cur = b""; pos = 0
    for tt, n in ev:
        cur += bytes(buf[pos:pos + n]); pos += n
        while b"\n" in cur:
            l, cur = cur.split(b"\n", 1); lines.append((tt - tl, l.decode(errors="replace").rstrip("\r")))
    return bytes(buf).decode(errors="replace"), (ok, tl, r.stdout[-300:] + r.stderr[-300:]), lines

if __name__ == "__main__":
    text, info, lines = run(sys.argv[1], sys.argv[2], float(sys.argv[3]))
    print(info[:2]); print("\n".join("%7.3f %s" % x for x in lines))
    if len(sys.argv) > 4: open(sys.argv[4], "w").write("\n".join("%.3f %s" % x for x in lines) + "\n")
