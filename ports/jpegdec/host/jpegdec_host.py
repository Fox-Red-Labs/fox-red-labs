#!/usr/bin/env python3
"""Drive the JPEGDEC image on the LP-MSPM0L2228 over its serial port and compare every decode with the Mac build of the same library.

  jpegdec_host.py run <image.out> <mac-binary> <log-prefix> [--no-flash] [--quick] [--board-serial <probe serial>]

Flashes the image with DSLite (unless --no-flash), waits for the board's READY line, then for every configuration in MATRIX asks the board to decode the image
(`D <image> <opts> <pix> 1`: pixels folded into a CRC) and runs the Mac binary on the same configuration (`one`). A configuration passes when the board's width, height,
type, bits per pixel, subsampling, return code, error code, pixel count, byte count, draw-call count and CRC all equal the Mac build's. Then a timed pass
(`D ... 0`: the callback only counts) three times per configuration, the median kept; the clock check (the board waits 8 s of its own clock, the Mac times it);
and the stack high-water mark. Writes <log-prefix>-summary.json and prints PASS or FAIL lines and `RESULT passed/total`.
Run under `python3 tools/frl/lock.py exec --serial <probe serial> --`."""
import fcntl, json, os, re, select, statistics, struct, subprocess, sys, termios, time
HERE = os.path.dirname(os.path.abspath(__file__)); REPO = os.path.abspath(os.path.join(HERE, "..", "..", ".."))
DSFLASH = os.path.join(REPO, "mspm0l2228", "bench", "dsflash.sh")
SER = os.environ.get("PROBE_SERIAL", "<probe serial>")
IMAGES = ["tulips", "st_peters", "zebra", "base_160x120", "grey_160x120", "rst_odd_157x93", "prog_160x120"]
COLOUR = ["tulips", "st_peters", "zebra", "base_160x120", "rst_odd_157x93"]
MATRIX = []                       # (image, opts, pix)
for im in IMAGES:
    for sc in (0, 2, 4, 8): MATRIX.append((im, sc, 0))                       # RGB565 little endian, every scale
for im in COLOUR:
    for sc in (0, 8): MATRIX.append((im, sc, 2))                             # RGB8888
    for sc in (0, 2, 4, 8): MATRIX.append((im, 64 | sc, 0))                  # luma only (JPEG_LUMA_ONLY)
for im in ("tulips", "base_160x120"): MATRIX.append((im, 0, 1))              # RGB565 big endian
MATRIX.append(("thumb_test", 32, 0))                                          # the EXIF thumbnail (JPEG_EXIF_THUMBNAIL)
MATRIX.append(("grey_160x120", 64, 0))                                        # luma only on a greyscale file
TIMED = [(im, sc) for im in ("tulips", "st_peters", "zebra", "base_160x120", "grey_160x120", "rst_odd_157x93", "prog_160x120") for sc in (0, 2, 4, 8)]
RESULTS = []

def check(name, ok, detail=""):
    RESULTS.append((name, bool(ok), detail)); print("%s %s %s" % ("PASS" if ok else "FAIL", name, detail if not ok else ""), flush=True); return ok

def kv(line):
    d = dict(re.findall(r"(\w+)=(\S+)", line)); d["name"] = line.split()[1] if line[0] == "R" else ""; return d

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
                l, self.buf = self.buf.split(b"\n", 1); return l.decode("ascii", "replace").strip()
            self._read(0.1)
        raise TimeoutError("no reply")
    def cmd(self, c, timeout=60):
        self._read(0.01); self.buf = b""; os.write(self.fd, c.encode() + b"\n")
        want = {"I": "I", "N": "N", "D": "R", "C": "C"}[c[0]]
        end = time.monotonic() + timeout
        while True:                                      # a READY line from a start-up that just happened is skipped
            l = self.readline(max(0.1, end - time.monotonic()))
            if l.startswith(want + " ") or l.startswith("E "): return l

def mac(exe, im, opts, pix):
    return kv(subprocess.run([exe, "one", im, str(opts), str(pix)], capture_output=True, text=True, check=True).stdout.strip())

KEYS = ["open", "rc", "err", "w", "h", "type", "bpp", "sub", "pixels", "bytes", "crc", "calls"]

def main():
    a = sys.argv; img, exe, prefix = a[2], a[3], a[4]
    global SER
    if "--board-serial" in a: SER = a[a.index("--board-serial") + 1]
    if "--no-flash" not in a:
        r = subprocess.run([DSFLASH, img], capture_output=True, text=True); check("flash", r.returncode == 0, r.stdout[-200:] + r.stderr[-200:])
        time.sleep(1.0)
    b = Board(); info = {"image": os.path.basename(img)}
    # find the board: a reset is not needed after DSLite; ask for I, and wait for READY if it just started
    t0 = time.monotonic(); reply = None
    while time.monotonic() - t0 < 6:
        try: reply = b.cmd("I", 1.5); break
        except TimeoutError: pass
    check("board_answers", reply is not None and reply.startswith("I jpegdec"), str(reply))
    if reply is None: return finish(prefix, info)
    d = kv("R " + reply); info["state_bytes"] = int(d["state_bytes"]); info["stack_free_idle"] = int(d["stack_free"])
    n = b.cmd("N"); cnt = int(re.search(r"count=(\d+)", n).group(1)); info["images"] = {}
    for _ in range(cnt):
        l = b.readline().split(); info["images"][l[1]] = int(l[2].split("=")[1])
    # ---- exact comparison with the Mac build, every configuration
    cfg = []
    for (im, opts, pix) in MATRIX:
        name = "%s/o%d/p%d" % (im, opts, pix); m = mac(exe, im, opts, pix)
        try: r = kv(b.cmd("D %s %d %d 1" % (im, opts, pix)))
        except Exception as e: check(name, False, "board: %s" % e); continue
        bad = [(k, r.get(k), m.get(k)) for k in KEYS if r.get(k) != m.get(k)]
        check(name, not bad, "differs from the Mac build: %s" % bad)
        cfg.append({"cfg": name, "board": {k: r.get(k) for k in KEYS}, "mac": {k: m.get(k) for k in KEYS}, "match": not bad, "stack_free": int(r.get("stack_free", -1))})
    info["configs"] = cfg
    info["stack_free_min"] = min(c["stack_free"] for c in cfg)
    if "--quick" in a: return finish(prefix, info)
    # ---- timing: counting callback, three decodes each, median; megapixels a second from the pixels the callback was handed
    timing = []
    for (im, sc) in TIMED:
        ts = []
        for _ in range(3):
            r = kv(b.cmd("D %s %d 0 0" % (im, sc))); ts.append(int(r["ticks"])); px = int(r["pixels"]); calls = int(r["calls"])
        us = statistics.median(ts) / 32.0
        timing.append({"image": im, "scale": sc, "us": us, "runs_us": [t / 32.0 for t in ts], "pixels": px, "calls": calls, "mpix_per_s": round(px / us, 4)})
        print("TIME %s opts=%d %.0f us (%s) pixels=%d %.3f Mpix/s" % (im, sc, us, ",".join("%.0f" % (t / 32.0) for t in ts), px, px / us), flush=True)
    info["timing"] = timing
    # ---- the same decode with the CRC callback, to show what the fold costs
    cs = []
    for _ in range(3): cs.append(int(kv(b.cmd("D tulips 0 0 1"))["ticks"]) / 32.0)
    info["tulips_full_with_crc_us"] = statistics.median(cs)
    # ---- board clock against the Mac over 8 s
    t = time.monotonic(); r = b.cmd("C 8000", 30); host = time.monotonic() - t
    ms = int(re.search(r"ms=(\d+)", r).group(1)); ticks = int(re.search(r"ticks=(\d+)", r).group(1))
    info["clock_ratio_ticks"] = round((ticks / 32000.0) / (host * 1000.0), 5); info["clock_host_s"] = round(host, 4)
    info["clock_off_percent"] = round((info["clock_ratio_ticks"] - 1) * 100, 3)
    return finish(prefix, info)

def finish(prefix, info):
    ok = sum(1 for r in RESULTS if r[1]); info["passed"] = ok; info["total"] = len(RESULTS); info["failed"] = [r[0] for r in RESULTS if not r[1]]
    json.dump(info, open(prefix + "-summary.json", "w"), indent=1); print("RESULT %d/%d passed" % (ok, len(RESULTS)), flush=True)
    return 0 if ok == len(RESULTS) else 1

if __name__ == "__main__":
    sys.exit(main())
