#!/usr/bin/env python3
"""Drive the TinyGo proof image on the LP-MSPM0G3519 and count its pass lines.
  python3 ports/tinygo-mspm0/host/run_proof.py --probe <serial> [--seconds 330,40,40] [--no-flash] [--log-dir logs]
Needs pyserial. The console (/dev/cu.usbmodem<serial>1, 115200 8N1) is opened once per run, before `frl flash` writes the image, and held open
until the run's time is up, so the banner is not missed. A run has 7 checks: the five program checks (banner, pingpong, sleep, alloc, switch),
the program's own "done" line (pass=5 fail=0), and a regularity check on the one-second ticks (every step 1,000,000 us +- 2,000 us on the board's
own timer, at least 10 ticks). The line fit of board time against the Mac's receive time (seconds per host second) is printed and written to the log
when the run lasts 300 s or more. Counts restart at each banner line, because the old image keeps printing on the port until the new one is written."""
import argparse, pathlib, re, subprocess, sys, time
import serial

HERE = pathlib.Path(__file__).resolve().parent.parent
REPO = HERE.parent.parent
NEED = ["banner", "pingpong", "sleep", "alloc", "switch"]


def fit(xs, ys):
    n = len(xs); mx = sum(xs) / n; my = sum(ys) / n
    sxx = sum((x - mx) ** 2 for x in xs); sxy = sum((x - mx) * (y - my) for x, y in zip(xs, ys))
    b = sxy / sxx; a = my - b * mx
    res = [y - (a + b * x) for x, y in zip(xs, ys)]
    return b, (sum(r * r for r in res) / n) ** 0.5, max(abs(r) for r in res)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--probe", required=True)
    ap.add_argument("--seconds", default="330,40,40", help="capture time of each run, comma separated; the number of runs is the number of values")
    ap.add_argument("--image", default=str(HERE / "out/proof.elf"))
    ap.add_argument("--no-flash", action="store_true")
    ap.add_argument("--log-dir", default=str(HERE / "logs"))
    a = ap.parse_args()
    runs = [float(x) for x in a.seconds.split(",")]
    port = f"/dev/cu.usbmodem{a.probe}1"
    logdir = pathlib.Path(a.log_dir); logdir.mkdir(exist_ok=True)
    allok = True
    for i, secs in enumerate(runs, 1):
        log = open(logdir / f"proof-run{i}.txt", "w")
        s = serial.Serial(port, 115200, timeout=0.2)
        s.reset_input_buffer()
        if not a.no_flash:
            r = subprocess.run([sys.executable, str(REPO / "tools/frl/frl.py"), "flash", "--board", "mspm0g3519", "--image", a.image, "--probe", a.probe],
                               capture_output=True, text=True, timeout=240)
            log.write(f"# flash exit {r.returncode}\n")
            if r.returncode != 0:
                print(f"run {i}: flash failed: {r.stdout[-300:]}{r.stderr[-300:]}"); return 1
        t0 = time.time(); buf = b""; got = {}; done = None; ticks = []
        while time.time() - t0 < secs:
            buf += s.read(512)
            while b"\n" in buf:
                ln, buf = buf.split(b"\n", 1)
                now = time.time()
                t = ln.decode(errors="replace").strip()
                log.write(f"{now - t0:9.3f} {t}\n")
                m = re.match(r"TGPROOF (PASS|FAIL) (\w+)(.*)", t)
                if m: got[m.group(2)] = (m.group(1) == "PASS", m.group(3).strip())
                m = re.match(r"TGPROOF banner", t)
                if m:   # a start: drop what the previous image printed while the flash was being written
                    got = {"banner": (True, t)}; done = None; ticks = []
                m = re.match(r"TGPROOF done pass=(\d+) fail=(\d+)", t)
                if m: done = (int(m.group(1)), int(m.group(2)))
                m = re.match(r"TGPROOF tick (\d+) (\d+)$", t)
                if m: ticks.append((now, int(m.group(1)), int(m.group(2))))
        s.close(); log.close()
        checks = {k: bool(got.get(k, (False,))[0]) for k in NEED}
        checks["done_line"] = done == (5, 0)
        steps = [b[2] - a_[2] for a_, b in zip(ticks, ticks[1:]) if b[1] == a_[1] + 1]
        checks["tick_regular"] = len(steps) >= 10 and all(abs(d - 1_000_000) <= 2000 for d in steps)
        ok = sum(checks.values())
        allok &= ok == len(checks)
        line = f"run {i}: {ok} of {len(checks)} checks pass ({', '.join(k for k, v in checks.items() if not v) or 'none failed'}); {len(ticks)} ticks in {secs:.0f} s"
        if len(ticks) >= 20:
            slope, rms, mx = fit([t[0] for t in ticks], [t[2] / 1e6 for t in ticks])
            line += f"; board seconds per host second {slope:.6f} (line fit of {len(ticks)} ticks over {ticks[-1][0] - ticks[0][0]:.0f} s, rms residual {rms * 1000:.2f} ms, max {mx * 1000:.2f} ms)"
        print(line)
        for k in NEED:
            if k in got: print("   ", k, got[k][1][:200])
        with open(logdir / "summary.txt", "a" if i > 1 else "w") as f: f.write(line + "\n")
    return 0 if allok else 1


if __name__ == "__main__":
    sys.exit(main())
