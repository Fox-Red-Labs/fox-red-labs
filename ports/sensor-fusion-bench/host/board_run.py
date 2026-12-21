#!/usr/bin/env python3
"""Read the sensor-fusion benchmark from a flashed board: reset it N times through its probe, keep each console log.

  python3 host/board_run.py --serial <probe serial> --board mspm0g3507 --sum9 06e9a223 --runs 3 --out <empty folder>

Writes <out>/board-<board>-run<k>.txt (host seconds since the reset, then the line) and <out>/board-<board>-summary.txt.
Needs the image already flashed and CCStudio (TI's xds110reset, found like frl finds it; override with --xds110reset).
Refuses to overwrite an existing log unless --overwrite is given. Python standard library only. SPDX-License-Identifier: BSD-3-Clause
"""
import argparse, os, re, select, shlex, subprocess, sys, termios, time
from pathlib import Path


def find_xds110reset():
    """xds110reset sits next to xdsdfu in the CCStudio install; tools/frl/toolpath.py finds xdsdfu for any version."""
    tp = Path(__file__).resolve().parents[3] / "tools" / "frl" / "toolpath.py"
    r = subprocess.run([sys.executable, str(tp), "xdsdfu"], capture_output=True, text=True) if tp.exists() else None
    if r and r.returncode == 0 and r.stdout.strip():
        return str(Path(r.stdout.strip()).with_name("xds110reset"))
    return None


def open_port(path):
    fd = os.open(path, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
    a = termios.tcgetattr(fd)
    a[0] = a[1] = a[3] = 0
    a[2] = termios.CS8 | termios.CREAD | termios.CLOCAL
    a[4] = a[5] = termios.B115200
    termios.tcsetattr(fd, termios.TCSANOW, a)
    return fd


def one_run(fd, serial, xds, timeout, load=None):
    termios.tcflush(fd, termios.TCIFLUSH)
    r = subprocess.run(load or [xds, "-s", serial, "-a", "toggle", "-d", "100"], capture_output=True, text=True)
    if r.returncode and load:
        sys.exit("load failed: " + (r.stdout + r.stderr)[-600:].replace(serial, "<probe serial>"))
    if r.returncode:
        sys.exit("reset failed: " + (r.stdout + r.stderr).replace(serial, "<probe serial>"))
    t0, buf, lines = time.monotonic(), b"", []
    while time.monotonic() - t0 < timeout:
        if not select.select([fd], [], [], 0.2)[0]:
            continue
        buf += os.read(fd, 4096)
        now = time.monotonic() - t0
        while b"\n" in buf:
            raw, buf = buf.split(b"\n", 1)
            s = raw.decode("ascii", "replace").strip()
            if "fb v1" in s:          # a boot banner starts the run; anything before it is from before the reset
                s, lines = s[s.index("fb v1"):], []
            if s:
                lines.append((now, s))
            if s == "fb done":
                return lines, True
    return lines, False


def main():
    p = argparse.ArgumentParser()
    p.add_argument("--serial", required=True)
    p.add_argument("--board", required=True)
    p.add_argument("--sum9", required=True)
    p.add_argument("--runs", type=int, default=3)
    p.add_argument("--timeout", type=float, default=60)
    p.add_argument("--port")
    p.add_argument("--xds110reset", default=None, help="path to xds110reset (default: found next to xdsdfu)")
    p.add_argument("--overwrite", action="store_true", help="replace existing logs in --out")
    p.add_argument("--load", help="RAM image: run this command (it loads and starts the image) instead of a reset before each run; "
                   "the time column then starts when it returns, so there is no clock check")
    p.add_argument("--out", default="logs")
    a = p.parse_args()
    a.xds110reset = a.load or a.xds110reset or find_xds110reset() or sys.exit("xds110reset not found: install CCStudio or pass --xds110reset")
    os.makedirs(a.out, exist_ok=True)
    names = [f"{a.out}/board-{a.board}-run{k}.txt" for k in range(1, a.runs + 1)] + [f"{a.out}/board-{a.board}-summary.txt"]
    old = [n for n in names if os.path.exists(n)]
    if old and not a.overwrite:
        sys.exit("refusing to overwrite " + ", ".join(old) + "; use an empty --out folder, or --overwrite")
    fd, out, good = open_port(a.port or f"/dev/cu.usbmodem{a.serial}1"), [], 0
    for k in range(1, a.runs + 1):
        lines, done = one_run(fd, a.serial, a.xds110reset, a.timeout, shlex.split(a.load) if a.load else None)
        with open(f"{a.out}/board-{a.board}-run{k}.txt", "w") as f:
            f.writelines(f"{t:8.3f}  {s}\n" for t, s in lines)
        text = "\n".join(s for _, s in lines)
        m9, m6 = re.search(r"sum9=(\w+)", text), re.search(r"sum6=(\w+)", text)
        hz = re.search(r"clock_hz=(\d+)", text)
        cost = re.search(r"startup_cycles_per_update_x10 9axis=(\d+) 6axis=(\d+) steady_cycles_per_update_x10 9axis=(\d+) 6axis=(\d+)", text)
        ok = bool(done and cost and m9 and m9.group(1) == a.sum9)
        good += ok
        out.append(f"run {k}: {'PASS' if ok else 'FAIL'} done={done} clock_hz={hz and hz.group(1)} sum9={m9 and m9.group(1)} "
                   f"sum6={m6 and m6.group(1)} " + (("cycles per update: startup 9-axis %.1f, 6-axis %.1f; steady 9-axis %.1f, 6-axis %.1f"
                   % tuple(int(x) / 10 for x in cost.groups())) if cost else "no cost line"))
        # clock check: host time between the first and last pass lines against the cycles those passes counted
        ps = [(t, sum(int(x) for x in re.findall(r" c[96e]=(\d+)", s)), len(s) + 2) for t, s in lines if s.startswith("fb pass=")]
        if len(ps) > 1 and hz and not a.load:
            host, cyc, chars = ps[-1][0] - ps[0][0], sum(c for _, c, _ in ps[1:]), sum(n for _, _, n in ps[1:])
            out.append(f"       host {host:.3f} s between pass lines; counted cycles {cyc / int(hz.group(1)):.3f} s plus up to {chars * 10 / 115200:.3f} s of printing")
    out.append(f"{good} of {a.runs} runs passed (sum9 expected {a.sum9})")
    os.close(fd)
    with open(f"{a.out}/board-{a.board}-summary.txt", "w") as f:
        f.write("\n".join(out) + "\n")
    print("\n".join(out))
    return 0 if good == a.runs else 1


if __name__ == "__main__":
    sys.exit(main())
