#!/usr/bin/env python3
"""Proof run for the OpenBLT port on the LP-MSPM0G5187. One run = the checks below, printed with the Mac's clock; the last line is RESULT PASS or RESULT FAIL.

  1  download app v1 with OpenBLT's BootCommander, read its console line            -> "OBLT-APP v1"
  2  download app v2 the same way                                                     -> "OBLT-APP v2" (and no v1 line)
  3  start the 51.5 kB image v3, kill BootCommander at about 40 percent of the programming (the serial port closes mid-transfer);
  3a without a reset: a new BootCommander connects to the same bootloader and downloads v2   -> "OBLT-APP v2"
  3b start v3 again, kill it, reset: the half-written image must not start (no console line in 2.5 s after the 1 s window), then a download of v1 succeeds
  4  full download of v3 (51.5 kB) and of v1 (2.4 kB), wall time of BootCommander, flash-driver time from the board's own counters
  5  start-up: three resets with a valid application, Mac time from the end of the reset call to the first console byte

Every reset is the reset line (xds110reset); a software reset over the debug link is not used. Needs: BootCommander built by host/build_host.sh, the bootloader flashed (flash.sh),
out/ built (build.sh), and Python with pyserial. Usage: proof.py --serial <probe serial> --images <out dir> --bootcommander <path> [--tag runN]"""
import argparse, os, pty, re, select, subprocess, sys, time
import serial

ap = argparse.ArgumentParser()
ap.add_argument("--serial", required=True)
ap.add_argument("--images", required=True)
ap.add_argument("--bootcommander", required=True)
ap.add_argument("--xds110reset", default=os.environ.get("XDS110RESET"), required=not os.environ.get("XDS110RESET"), help="path of TI xds110reset (or set XDS110RESET)")
ap.add_argument("--baud", type=int, default=115200)
a = ap.parse_args()
PORT = "/dev/cu.usbmodem%s1" % a.serial
T0 = time.time()
fails = 0
checks = 0
stats = {}

def log(msg):
    print("%8.3f %s" % (time.time() - T0, msg), flush=True)

def check(name, ok, detail=""):
    global fails, checks
    checks += 1
    if not ok:
        fails += 1
    log("%s %s %s" % ("PASS" if ok else "FAIL", name, detail))
    return ok

def reset():
    r = subprocess.run([a.xds110reset, "-s", a.serial], capture_output=True, text=True)
    return time.time()

def bootcommander(srec, kill_pct=None):
    """Runs BootCommander on a pty (so its progress is not held in a pipe buffer). Returns (rc, seconds, output, killed)."""
    m, s = pty.openpty()
    cmd = [a.bootcommander, "-s=xcp", "-t=xcp_rs232", "-d=" + PORT, "-b=%d" % a.baud, "-t6=400", srec]
    t0 = time.time()
    p = subprocess.Popen(cmd, stdout=s, stderr=s, close_fds=True)
    os.close(s)
    out = b""
    killed = False
    phase_prog = 0
    while True:
        r, _, _ = select.select([m], [], [], 0.2)
        if r:
            try:
                d = os.read(m, 4096)
            except OSError:
                d = b""
            if not d:
                break
            out += d
            if kill_pct is not None and not killed:
                txt = out.decode(errors="replace")
                k = [i.start() for i in re.finditer(r"Programming \d+ bytes", txt)]
                if len(k) >= 2:                      # the second programming segment holds the bulk of the image
                    pcts = [int(x) for x in re.findall(r"(\d+)%", txt[k[1]:])]
                    if pcts and max(pcts) >= kill_pct:
                        p.kill()
                        killed = True
        elif p.poll() is not None:
            break
    p.wait()
    os.close(m)
    return p.returncode, time.time() - t0, re.sub(r"\x1b\[[0-9;]*m", "", out.decode(errors="replace")), killed

LINE = re.compile(r"OBLT-APP v(\d+) t=(\d+)(?: bl_start_us=(\d+) erase_n=(\d+) erase_us=(\d+) prog_n=(\d+) prog_us=(\d+)| direct)?")

def console(seconds, want=2):
    """Reads the console for up to `seconds` and returns the parsed application lines."""
    s = serial.Serial(PORT, a.baud, timeout=0.2)
    t = time.time()
    buf = b""
    got = []
    while time.time() - t < seconds:
        buf += s.read(256)
        got = [m for m in LINE.finditer(buf.decode(errors="replace"))]
        if len(got) >= want:
            break
    s.close()
    return got

def version_of(lines):
    return sorted(set(int(m.group(1)) for m in lines))

def download(name, srec, expect_ver):
    reset()
    rc, sec, out, _ = bootcommander(srec)
    ok = rc == 0 and "Finishing programming session" in out and "[OK" in out.split("Finishing programming session")[-1][:40]
    lines = console(4.0)
    v = version_of(lines)
    check(name, ok and v == [expect_ver], "BootCommander rc=%s %.2f s, console versions=%s" % (rc, sec, v))
    return sec, lines

# ---- 1 and 2: two different versions in turn
d1, l1 = download("1 download v1 runs", os.path.join(a.images, "app_v1.srec"), 1)
d2, l2 = download("2 download v2 runs", os.path.join(a.images, "app_v2.srec"), 2)

# ---- 3: interrupted download
big = os.path.join(a.images, "app_v3.srec")
reset()
rc, sec, out, killed = bootcommander(big, kill_pct=40)
check("3 interrupted download was cut mid-transfer", killed and rc != 0, "killed=%s rc=%s after %.2f s" % (killed, rc, sec))
time.sleep(0.5)
rc, sec, out, _ = bootcommander(os.path.join(a.images, "app_v2.srec"))
lines = console(4.0)
check("3a same bootloader, no reset: new connect and download of v2 succeeds", rc == 0 and version_of(lines) == [2], "rc=%s %.2f s, console versions=%s" % (rc, sec, version_of(lines)))

reset()
rc, sec, out, killed = bootcommander(big, kill_pct=40)
check("3b interrupted again", killed, "after %.2f s" % sec)
reset()
t_r = time.time()
lines = console(2.5, want=1)
check("3b after a reset the half-written image does not start", len(lines) == 0, "application lines in 2.5 s: %d" % len(lines))
rc, sec, out, _ = bootcommander(os.path.join(a.images, "app_v1.srec"))
lines = console(4.0)
check("3b bootloader still in control: download of v1 succeeds", rc == 0 and version_of(lines) == [1], "rc=%s %.2f s, console versions=%s" % (rc, sec, version_of(lines)))

# ---- 4: full download times
def timed(name, srec, ver):
    sec, lines = download(name, srec, ver)
    m = lines[-1] if lines else None
    if m and m.group(3):
        stats[name] = (sec, int(m.group(3)), int(m.group(4)), int(m.group(5)), int(m.group(6)), int(m.group(7)))
        log("STAT %s: BootCommander %.3f s; bootloader erased %s sectors in %s us, programmed %s words in %s us (board counters)" % (name, sec, m.group(4), m.group(5), m.group(6), m.group(7)))
    return sec
timed("4 download v3 51.5 kB", big, 3)
timed("4 download v1 2.4 kB", os.path.join(a.images, "app_v1.srec"), 1)

# ---- 5: start-up with a valid application: reset, first console byte
ups = []
for i in range(3):
    s = serial.Serial(PORT, a.baud, timeout=0.05)
    s.reset_input_buffer()
    t_end = reset()
    first = None
    buf = b""
    while time.time() - t_end < 4.0:
        d = s.read(64)
        if d:
            buf += d
            if b"OBLT-APP" in buf:
                first = time.time() - t_end
                break
    s.close()
    ups.append(first)
    log("STARTUP reset end to first console byte %s s" % ("%.3f" % first if first else "none"))
    time.sleep(1.5)
check("5 start-up: application line after each of 3 resets", all(u is not None for u in ups), "seconds: %s" % ", ".join("%.3f" % u for u in ups if u))
lines = console(3.0)
if lines and lines[-1].group(3):
    log("STAT bootloader main-to-jump on the board (timer start to jump, backdoor wait included): %s us" % lines[-1].group(3))

log("RESULT %s (%d checks, %d fails)" % ("PASS" if fails == 0 else "FAIL", checks, fails))
sys.exit(1 if fails else 0)
