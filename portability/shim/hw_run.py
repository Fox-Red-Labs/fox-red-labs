#!/usr/bin/env python3
"""Flash one shim example to the LP-MSPM0G3507, drive its console and check what comes back. Back the board up first (frl backup).
  hw_run.py <image.out> <log> [--secs 12] [--send 'text' ...] [--expect REGEX ...]
--send strings go to the backchannel one second apart after the board has printed (\\r and \\n escapes are read); --expect regexes must each match the capture.
Run it under the probe lock:  python3 tools/frl/lock.py exec --serial <probe serial> -- python3 portability/shim/hw_run.py ...
Exit 0 when every expectation matched, 1 when one did not. The capture, the flash output and the verdicts are written to <log>."""
import argparse, os, re, select, subprocess, sys, termios, time
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
ap = argparse.ArgumentParser()
ap.add_argument("image"); ap.add_argument("log")
ap.add_argument("--secs", type=float, default=12)  # seconds of console after the flash returns
ap.add_argument("--send", action="append", default=[])
ap.add_argument("--expect", action="append", default=[])
ap.add_argument("--probe", default=os.environ.get("FRL_PROBE") or os.environ.get("PROBE"))
ap.add_argument("--console", default=os.environ.get("FRL_PORT") or os.environ.get("CONSOLE"))
a = ap.parse_args()
if not a.probe or not a.console:
    sys.exit("hw_run.py needs the probe serial (--probe or FRL_PROBE) and the probe's backchannel console (--console or FRL_PORT, a /dev/cu.usbmodem... port)")

fd = os.open(a.console, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
t = termios.tcgetattr(fd)
t[0] = 0; t[1] = 0; t[2] = termios.CS8 | termios.CREAD | termios.CLOCAL; t[3] = 0
t[4] = t[5] = termios.B115200
t[6][termios.VMIN] = 0; t[6][termios.VTIME] = 0
termios.tcsetattr(fd, termios.TCSANOW, t)
buf = bytearray(); t0 = time.time()

def pump(sec):
    end = time.time() + sec
    while time.time() < end:
        r, _, _ = select.select([fd], [], [], 0.05)
        if r:
            try: buf.extend(os.read(fd, 4096))
            except BlockingIOError: pass

# capture while the flash runs: the board boots into the new image the moment frl resets it
pr = subprocess.Popen([sys.executable, str(REPO / "tools/frl/frl.py"), "flash", "--board", "mspm0g3507", "--image", a.image, "--probe", a.probe], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
while pr.poll() is None: pump(0.2)
fl = subprocess.CompletedProcess(pr.args, pr.returncode, pr.stdout.read(), "")
note = ""
reset_ok = True
ok_flash = fl.returncode == 0
if not ok_flash and "FRL-E032" in fl.stdout:
    # OpenOCD's own `program verify` reports a mismatch on some of these images where frl's read-back of the flash against the image is exact.
    # Accept only when verify-image says the flash holds exactly the image.
    vi = subprocess.run([sys.executable, str(REPO / "tools/frl/frl.py"), "verify-image", "--board", "mspm0g3507", "--image", a.image, "--probe", a.probe], capture_output=True, text=True)
    note = "\n[hw_run] E032 from the flash step; verify-image says: " + (vi.stdout + vi.stderr).strip().splitlines()[-1]
    ok_flash = vi.returncode == 0
if ok_flash:
    # the host keeps old console bytes while the port is closed: drop everything read so far, then reset so the capture holds one clean boot
    sys.path.insert(0, str(REPO / "tools/frl")); import ops, target
    code, o = target.run(ops.board_route("mspm0g3507"), a.probe, ["reset halt", "sleep 200"], timeout=60)
    pump(0.5); buf.clear()
    code2, o = target.run(ops.board_route("mspm0g3507"), a.probe, ["reset run"], timeout=60)
    note += f"\n[hw_run] reset halt rc={code} reset run rc={code2}"
    reset_ok = (code == 0 and code2 == 0)
    fl = subprocess.CompletedProcess(pr.args, 0, fl.stdout + note, "")
t0 = time.time(); pump(1.5)
for s in a.send:
    os.write(fd, s.encode().decode("unicode_escape").encode()); pump(1.0)
pump(max(0.0, a.secs - (time.time() - t0)))
os.close(fd)
text = buf.decode("latin1")
verdicts = [(e, bool(re.search(e, text, re.S))) for e in a.expect]
out = [f"# {a.image} sent={a.send!r} flash_rc={fl.returncode} secs={a.secs}", "## flash", fl.stdout + fl.stderr, "## console (raw)", text, "## verdicts"] + ([] if reset_ok else ["FAIL reset (the capture may be from an unreset board)"]) + [f"{'PASS' if v else 'FAIL'} {e}" for e, v in verdicts]
Path(a.log).write_text("\n".join(out) + "\n")
print("\n".join(out[-(len(verdicts) + 1):]) if verdicts else text[-400:])
sys.exit(0 if fl.returncode == 0 and reset_ok and all(v for _, v in verdicts) else 1)
