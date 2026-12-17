#!/usr/bin/env python3
"""Drive the Mbed TLS image on the LP-MSPM0L2228 over its serial port and count what passes.

  mbedtls_host.py run <image.out> <log-prefix> [--no-flash] [--board-serial <probe serial>]
  mbedtls_host.py clock <log-prefix> [--seconds 330] [--board-serial <probe serial>]

run: flashes the image with DSLite (unless --no-flash), waits for the READY line, then
  T <name> for each of the library's own self-tests (sha256 aes gcm ccm mpi ecp drbg entropy); a test passes when the board returns rc=0 and every
    "passed"/"failed" line it streamed says passed; the number of "passed" lines is the pass count;
  K <name> for our own checks (RFC 4231 HMAC, RFC 5869 HKDF, RFC 7748 X25519, ECDSA sign and verify, ECDH, the DRBG, raw TRNG words); for ECDSA the Mac
    also verifies the board's signature with the `cryptography` package, so the check does not rest on the board agreeing with itself;
  B <name> <iters> for the timings (SHA-256 of 1 kB, AES-128-GCM of 1 kB, ECDSA P-256 sign, ECDSA P-256 verify).
  Writes <log-prefix>-transcript.txt and <log-prefix>-summary.json and prints PASS / FAIL lines and `RESULT passed/total`.
clock: asks the board for its 64-bit tick count every 10 s and fits a line against the Mac's monotonic clock (a fit over at least 5 minutes).
Run under `python3 tools/frl/lock.py exec --serial <probe serial> --`. The serial port is addressed by probe serial only."""
import fcntl, json, os, re, select, statistics, struct, subprocess, sys, termios, time
HERE = os.path.dirname(os.path.abspath(__file__)); REPO = os.path.abspath(os.path.join(HERE, "..", "..", ".."))
DSFLASH = os.path.join(REPO, "mspm0l2228", "bench", "dsflash.sh")
SER = os.environ.get("PROBE_SERIAL", "<probe serial>")
SELF = ["sha256", "aes", "gcm", "ccm", "mpi", "ecp", "drbg", "entropy"]
CHECKS = ["hmac", "hkdf", "x25519", "ecdsa", "ecdh", "rng", "trng"]
BENCH = [("sha256", 20), ("gcm", 10), ("ecdsa_sign", 3), ("ecdsa_verify", 3), ("ecdh", 3)]
RESULTS = []; TRANSCRIPT = []

def check(name, ok, detail=""):
    RESULTS.append((name, bool(ok), detail)); print("%s %s %s" % ("PASS" if ok else "FAIL", name, detail if not ok else ""), flush=True); return ok

def kv(line):
    return dict(re.findall(r"(\w+)=(\S+)", line))

class Board:
    """The probe's serial port, opened by serial number, held open for the whole run (termios; no pyserial needed)."""
    def __init__(self, baud=921600):
        self.fd = os.open("/dev/cu.usbmodem%s1" % SER, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
        a = termios.tcgetattr(self.fd); a[0] = 0; a[1] = 0; a[2] = termios.CS8 | termios.CREAD | termios.CLOCAL; a[3] = 0
        termios.tcsetattr(self.fd, termios.TCSANOW, a); fcntl.ioctl(self.fd, 0x80045402, struct.pack("i", baud)); self.buf = b""
    def _read(self, wait):
        if select.select([self.fd], [], [], wait)[0]:
            try: self.buf += os.read(self.fd, 4096)
            except BlockingIOError: pass
    def readline(self, timeout=30):
        end = time.monotonic() + timeout
        while time.monotonic() < end:
            if b"\n" in self.buf:
                l, self.buf = self.buf.split(b"\n", 1); l = l.decode("ascii", "replace").strip(); TRANSCRIPT.append(l); return l
            self._read(0.1)
        raise TimeoutError("no reply")
    def cmd(self, c, want, timeout=60):
        """Send one command; return (streamed lines, the reply line that starts with `want ` or with `E `)."""
        self._read(0.01); self.buf = b""; TRANSCRIPT.append("> " + c); os.write(self.fd, c.encode() + b"\n")
        end = time.monotonic() + timeout; lines = []
        while True:
            l = self.readline(max(0.1, end - time.monotonic()))
            if l.startswith(want + " "): return lines, l
            lines.append(l)

def finish(prefix, info):
    passed = sum(1 for r in RESULTS if r[1])
    info["checks"] = [{"name": n, "ok": ok, "detail": d} for n, ok, d in RESULTS]
    info["transcript_lines"] = len(TRANSCRIPT)
    open(prefix + "-transcript.txt", "w").write("\n".join(TRANSCRIPT) + "\n")
    json.dump(info, open(prefix + "-summary.json", "w"), indent=1)
    print("RESULT %d/%d" % (passed, len(RESULTS)), flush=True)

def ecdsa_mac_verify(lines):
    """The board printed `E ecdsa pub=.. hash=.. sig=..`; verify with the cryptography package."""
    from cryptography.hazmat.primitives.asymmetric import ec
    from cryptography.hazmat.primitives.asymmetric.utils import Prehashed
    from cryptography.hazmat.primitives import hashes
    from cryptography.exceptions import InvalidSignature
    d = kv([l for l in lines if l.startswith("E ecdsa")][0])
    pub = ec.EllipticCurvePublicKey.from_encoded_point(ec.SECP256R1(), bytes.fromhex(d["pub"])); h = bytes.fromhex(d["hash"]); sig = bytes.fromhex(d["sig"])
    pub.verify(sig, h, ec.ECDSA(Prehashed(hashes.SHA256())))
    h2 = bytes([h[0] ^ 1]) + h[1:]
    try: pub.verify(sig, h2, ec.ECDSA(Prehashed(hashes.SHA256()))); return False
    except InvalidSignature: return True

def main():
    a = sys.argv; global SER
    if "--board-serial" in a: SER = a[a.index("--board-serial") + 1]
    if a[1] == "clock": return clock(a)
    img, prefix = a[2], a[3]
    if "--no-flash" not in a:
        r = subprocess.run([DSFLASH, img], capture_output=True, text=True); check("flash", r.returncode == 0, r.stdout[-200:] + r.stderr[-200:])
        time.sleep(1.0)
    b = Board(); info = {"image": os.path.basename(img), "self": {}, "checks_board": {}, "bench": {}}
    t0 = time.monotonic(); reply = None
    while time.monotonic() - t0 < 8:
        try: reply = b.cmd("I", "I", 1.5)[1]; break
        except TimeoutError: pass
    check("board_answers", reply is not None and reply.startswith("I mbedtls"), str(reply))
    if reply is None: return finish(prefix, info)
    info["info"] = reply; stack_free_min = 1 << 30; heap_peak_max = 0; total_pass = 0
    for name in SELF:
        try: lines, r = b.cmd("T " + name, "R", 900)
        except TimeoutError: check("self_" + name, False, "no reply"); continue
        d = kv(r); np_ = sum(1 for l in lines if l.rstrip().endswith("passed")); nf = sum(1 for l in lines if l.rstrip().endswith("failed"))
        ok = d.get("rc") == "0" and nf == 0 and np_ > 0
        check("self_" + name, ok, "%s passed=%d failed=%d" % (r, np_, nf)); total_pass += np_
        info["self"][name] = {"rc": d.get("rc"), "passed_lines": np_, "failed_lines": nf, "ticks": int(d.get("ticks", 0)), "heap_peak": int(d.get("heap_peak", 0)), "heap_left": int(d.get("heap_left", 0)), "stack_free": int(d.get("stack_free", 0))}
        stack_free_min = min(stack_free_min, int(d.get("stack_free", 1 << 30))); heap_peak_max = max(heap_peak_max, int(d.get("heap_peak", 0)))
    info["self_passed_lines"] = total_pass
    for name in CHECKS:
        try: lines, r = b.cmd("K " + name, "R", 120)
        except TimeoutError: check("check_" + name, False, "no reply"); continue
        d = kv(r); ok = d.get("rc") == "0"
        if name == "ecdsa" and ok:
            try: ok = ecdsa_mac_verify(lines)
            except Exception as e: ok = False; r += " mac_verify_error=%r" % e
            check("check_ecdsa_mac_verifies_board_signature", ok, r)
        check("check_" + name, d.get("rc") == "0", r)
        info["checks_board"][name] = {"rc": d.get("rc"), "ticks": int(d.get("ticks", 0)), "heap_peak": int(d.get("heap_peak", 0)), "stack_free": int(d.get("stack_free", 0)), "line": [l for l in lines if l.startswith("E ")]}
        stack_free_min = min(stack_free_min, int(d.get("stack_free", 1 << 30))); heap_peak_max = max(heap_peak_max, int(d.get("heap_peak", 0)))
    for name, it in BENCH:
        try: lines, r = b.cmd("B %s %d" % (name, it), "B", 300)
        except TimeoutError: check("bench_" + name, False, "no reply"); continue
        d = kv(r); check("bench_" + name, d.get("rc") == "0", r)
        info["bench"][name] = {"iters": it, "ticks_each": int(d.get("ticks_each", 0)), "ms_each_nominal_32MHz": int(d.get("ticks_each", 0)) / 32000.0, "heap_peak": int(d.get("heap_peak", 0)), "stack_free": int(d.get("stack_free", 0))}
        stack_free_min = min(stack_free_min, int(d.get("stack_free", 1 << 30))); heap_peak_max = max(heap_peak_max, int(d.get("heap_peak", 0)))
    info["stack_free_min"] = stack_free_min; info["heap_peak_max"] = heap_peak_max
    finish(prefix, info)

def clock(a):
    prefix = a[2]; secs = 330
    if "--seconds" in a: secs = int(a[a.index("--seconds") + 1])
    b = Board(); xs = []; ys = []; t0 = time.monotonic(); end = t0 + secs
    while True:
        w0 = time.monotonic(); lines, r = b.cmd("M", "M", 5); w1 = time.monotonic()
        d = kv(r); xs.append((w0 + w1) / 2 - t0); ys.append(int(d["ticks"]) / 32e6)   # board time in nominal seconds (32 MHz)
        if time.monotonic() >= end: break
        time.sleep(10)
    n = len(xs); mx = sum(xs) / n; my = sum(ys) / n
    slope = sum((x - mx) * (y - my) for x, y in zip(xs, ys)) / sum((x - mx) ** 2 for x in xs)
    res = max(abs(y - (my + slope * (x - mx))) for x, y in zip(xs, ys))
    out = {"samples": n, "span_s": xs[-1] - xs[0], "board_over_mac": slope, "percent_fast": (slope - 1) * 100, "max_residual_s": res, "points": [[round(x, 3), round(y, 6)] for x, y in zip(xs, ys)]}
    print(json.dumps({k: v for k, v in out.items() if k != "points"})); json.dump(out, open(prefix + "-clock.json", "w"), indent=1)
    open(prefix + "-clock-transcript.txt", "w").write("\n".join(TRANSCRIPT) + "\n")

if __name__ == "__main__":
    main()
