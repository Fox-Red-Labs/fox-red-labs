#!/usr/bin/env python3
"""Power-loss test for littlefs on the LP-MSPM0L2228, driven from the Mac with no hands.

  python3 ports/littlefs/host/powerloss.py --a 100 --b 50 --log ports/littlefs/logs/powerloss.log

Needs the power-loss image (bash build.sh powerloss) on the board, xPack OpenOCD, and the probe serial port.
The image rewrites a 4 kB file and then a counter file in a loop. This script pulses the board's nRST pin
through the probe (OpenOCD mspm0_board_reset) at a random moment and reads the console line the next boot
prints about the file system it found.

Phase A: the loop has been running since READY; reset after a random 0 to 500 ms. The loop is mid-write at that moment.
Phase B: reset, then reset again a random 3 to 60 ms later, so the second reset can land in the boot's own
         work (mount, checks, boot counter file, log append).
A boot is clean when littlefs mounted without formatting, the counter, the 4 kB file (CRC and pattern) and
the log all read back whole, and the numbers are consistent:
  phase A: boot is the last boot, the log ends with that boot and gained no gap, 4 kB file seq == counter or counter + 1
  phase B: boot is the last boot or one more, log numbers rise (a skipped number is a log line the reset cut off),
           4 kB file seq == counter or counter + 1
Anything else, a format, a hang or a missing READY within 5 s, is counted as not clean and logged.
"""
import argparse, os, random, re, socket, subprocess, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import console

TRACE = None   # file: every byte read from the console and every reset, with a host time stamp
_read_some = console.read_some
def _traced_read_some(fd, timeout):
    d = _read_some(fd, timeout)
    if TRACE is not None and d:
        TRACE.write(f"{time.time():.4f} RX {d!r}\n")
    return d
console.read_some = _traced_read_some

OCD = os.path.expanduser(os.environ.get("OCD", "~/xpack-openocd-0.12.0-7"))

class Ocd:
    def __init__(self, serial):
        scripts = next(d for d in (f"{OCD}/openocd/scripts", f"{OCD}/share/openocd/scripts", f"{OCD}/scripts") if os.path.isdir(d))
        args = [f"{OCD}/bin/openocd", "-s", scripts, "-c", "gdb_port disabled", "-c", "tcl_port disabled",
                "-f", "interface/xds110.cfg", "-c", f"adapter serial {serial}", "-c", "adapter speed 2500",
                "-f", os.environ.get("OCD_TARGET", "target/ti_mspm0.cfg"), "-c", "telnet_port 4444", "-c", "reset_config srst_only srst_push_pull", "-c", "init"]
        if os.environ.get("OCD_AFTER_INIT"): args += ["-c", os.environ["OCD_AFTER_INIT"]]   # LP-MSPM33C321A: "poll off", see ports/littlefs-mspm33
        self.p = subprocess.Popen(args, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        for _ in range(100):
            try:
                self.s = socket.create_connection(("127.0.0.1", 4444), timeout=5); break
            except OSError:
                time.sleep(0.1)
        else:
            raise SystemExit("OpenOCD telnet port did not open")
        time.sleep(0.3); self.s.settimeout(2); self.s.recv(4096)
    def reset(self):
        """Pulse the board's nRST pin: assert, then release. Returns when both commands are sent (they run in a few ms)."""
        if TRACE is not None: TRACE.write(f"{time.time():.4f} RESET\n")
        self.s.sendall(b"adapter assert srst\n"); self.s.sendall(b"adapter deassert srst\n")
        time.sleep(0.004)
        try: self.s.recv(4096)
        except socket.timeout: pass
    def close(self):
        try: self.s.sendall(b"shutdown\n")
        except OSError: pass
        try: self.p.wait(5)
        except subprocess.TimeoutExpired: self.p.kill()

def drain(fd):
    while console.read_some(fd, 0.05):
        pass

def read_boot(fd, timeout=5.0, min_wait=0.12):
    """After a reset: collect console text, keep only what follows the last banner (an earlier boot may have been
    cut short and left its own lines in the pipe), and return (chk dict or None, lines, saw_ready)."""
    start = time.time(); buf = b""; seg = []
    while time.time() - start < timeout:
        buf += console.read_some(fd, 0.03)
        lines = [l.decode("latin1").strip() for l in buf.split(b"\n")[:-1]]
        lines = [l for l in lines if l]
        idx = max([i for i, l in enumerate(lines) if l.startswith("LFS v2.11.3")] or [0])
        seg = lines[idx:]
        if time.time() - start >= min_wait and any(l.startswith("READY") for l in seg):
            time.sleep(0.03); buf += console.read_some(fd, 0.03)   # catch a banner of a boot that follows
            lines = [l.decode("latin1").strip() for l in buf.split(b"\n")[:-1]]
            lines = [l for l in lines if l]
            idx = max([i for i, l in enumerate(lines) if l.startswith("LFS v2.11.3")] or [0])
            seg = lines[idx:]
            break
    chk = None
    for l in seg:
        if l.startswith("CHK "):
            chk = {k: int(v) for k, v in re.findall(r"(\w+)=(-?\d+)", l)}
    return chk, seg, any(l.startswith("READY") for l in seg)

def judge(chk, phase, prev_boot, prev_chk):
    """Return (clean, reason). prev_boot is the boot number printed by the last READY (None for the first boot)."""
    if chk is None: return False, "no CHK line"
    if chk["formatted"]: return False, "file system was formatted (mount failed)"
    if chk["boot"] < 0: return False, "boot counter unreadable"
    if chk["log"] < 0: return False, "log malformed"
    if chk["blob"] < -2: return False, f"4 kB file damaged (code {chk['blob']})"
    ctr, blob = chk["ctr"], chk["blob"]
    if blob >= 0 and ctr >= 0 and blob - ctr not in (0, 1): return False, f"counter {ctr} and 4 kB file {blob} disagree"
    if blob >= 0 and ctr < 0: return False, "counter missing while 4 kB file exists"
    if prev_boot is not None:
        if phase == "A":
            if chk["boot"] != prev_boot: return False, f"boot counter {chk['boot']} != {prev_boot}"
            # a boot that found its log one line short (last != boot) leaves a skipped number when it logs itself
            want_gaps = prev_chk["gaps"] + (1 if prev_chk["last"] != prev_chk["boot"] else 0)
            if chk["last"] != prev_boot or chk["gaps"] != want_gaps: return False, f"log last line {chk['last']} (want {prev_boot}), gaps {chk['gaps']} (want {want_gaps})"
        else:
            if chk["boot"] not in (prev_boot, prev_boot + 1): return False, f"boot counter {chk['boot']} not {prev_boot} or {prev_boot + 1}"
            if chk["last"] not in (chk["boot"], chk["boot"] - 1): return False, f"last log number {chk['last']} vs boot {chk['boot']}"
    return True, ""

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--a", type=int, default=100); ap.add_argument("--b", type=int, default=50)
    ap.add_argument("--probe", required=True, help="the board probe serial (xdsdfu -e)"); ap.add_argument("--seed", type=int, default=None)
    ap.add_argument("--log", default="powerloss.log"); ap.add_argument("--trace", default=None, help="write every console byte and reset with a time stamp to this file"); ap.add_argument("--gap", type=float, default=0.0, help="seconds to wait after each boot is read, before the next reset")
    a = ap.parse_args()
    global TRACE
    if a.trace: TRACE = open(a.trace, "w", buffering=1)
    seed = a.seed if a.seed is not None else int(time.time()); rnd = random.Random(seed)
    fd = console.open_port(console.port(a.probe)); ocd = Ocd(a.probe)
    out = open(a.log, "w")
    def log(s):
        print(s); out.write(s + "\n"); out.flush()
    log(f"# littlefs power-loss test, seed {seed}, {time.strftime('%Y-%m-%d %H:%M:%S')}")
    # Start from a known state: reset, read the first READY.
    drain(fd); ocd.reset(); chk, lines, ok = read_boot(fd, 8)
    if not ok:
        log("FATAL: no READY after the first reset; lines: " + " | ".join(lines)); ocd.close(); sys.exit(2)
    prev = int(re.search(r"boot=(\d+)", [l for l in lines if l.startswith("READY")][0]).group(1)); pchk = chk
    log(f"start: {' | '.join(l for l in lines if l.startswith(('CHK','READY')))}")
    clean = {"A": 0, "B": 0}; total = {"A": 0, "B": 0}; hangs = 0
    plan = ["A"] * a.a + ["B"] * a.b; rnd.shuffle(plan)
    for i, phase in enumerate(plan, 1):
        time.sleep(a.gap)
        if phase == "A":
            delay = rnd.uniform(0.0, 0.5)           # the loop has been running since READY
            time.sleep(delay)
            drain(fd); ocd.reset()
        else:
            delay = rnd.uniform(0.003, 0.060)       # reset, then a second reset this long after: lands in the boot's own writes
            drain(fd); ocd.reset(); time.sleep(delay); ocd.reset()
        chk, lines, ok = read_boot(fd, 5)
        total[phase] += 1
        if not ok:
            hangs += 1
            log(f"{i:3d} {phase} delay={delay*1000:5.0f} ms  NOT CLEAN: no READY in 5 s; lines: {' | '.join(lines)}")
            drain(fd); ocd.reset(); chk2, lines2, ok2 = read_boot(fd, 5)
            if not ok2:
                log("FATAL: board did not come back after another reset"); ocd.close(); sys.exit(3)
            prev = int(re.search(r"boot=(\d+)", [l for l in lines2 if l.startswith("READY")][0]).group(1)); pchk = chk2 or pchk; continue
        good, why = judge(chk, phase, prev, pchk)
        newboot = int(re.search(r"boot=(\d+)", [l for l in lines if l.startswith("READY")][0]).group(1))
        if good: clean[phase] += 1
        extra = [l for l in lines if not l.startswith(("CHK", "READY", "LFS v2.11.3"))]
        log(f"{i:3d} {phase} delay={delay*1000:5.0f} ms  {'clean' if good else 'NOT CLEAN: ' + why}  | " + " ".join(f"{k}={v}" for k, v in chk.items()) + f" -> boot {newboot}" + (f" (also: {' | '.join(extra)})" if extra else ""))
        prev = newboot; pchk = chk
    ocd.close()
    log(f"RESULT phase A (reset mid-write): {clean['A']} of {total['A']} boots clean")
    log(f"RESULT phase B (reset during boot): {clean['B']} of {total['B']} boots clean")
    log(f"RESULT all: {clean['A'] + clean['B']} of {total['A'] + total['B']} clean, {hangs} hangs")
    sys.exit(0 if clean['A'] + clean['B'] == total['A'] + total['B'] else 1)

if __name__ == "__main__":
    main()
