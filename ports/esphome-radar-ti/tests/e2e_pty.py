#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-3-Clause
"""End-to-end replay through ESPHome's host UART: no radar, no Home Assistant.

  e2e_pty.py --esphome <esphome binary> --yaml examples/radar-host.yaml --work <scratch dir> <replay.bin> <expected.csv> [--out log.txt]

Opens a pseudo-terminal pair, copies the example YAML into <work> with its uart `port` set to the pty's slave device
and the log level VERBOSE, compiles it for the host platform, starts the program, writes the replay frames into the pty,
and checks that the 'Radar targets' values the component published equal the per-frame counts in expected.csv, in order.
The component path in the YAML is made absolute. The program is stopped with SIGINT by process id.
"""
import argparse, os, pty, signal, subprocess, sys, tempfile, time, re


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("replay"); ap.add_argument("expected")
    ap.add_argument("--esphome", required=True); ap.add_argument("--yaml", required=True); ap.add_argument("--work", required=True)
    ap.add_argument("--out"); ap.add_argument("--ms-per-frame", type=float, default=15)
    ap.add_argument("--lost-wait", type=float, default=6.5)
    a = ap.parse_args()
    master, slave = pty.openpty()
    sname = os.ttyname(slave)
    here = os.path.dirname(os.path.abspath(a.yaml))
    y = open(a.yaml).read().replace("/dev/ttyRADAR", sname).replace("level: INFO", "level: VERBOSE")
    y = y.replace("path: ../components", "path: " + os.path.abspath(os.path.join(here, "../components"))).replace("frl-radar-host", "frl-radar-e2e")
    os.makedirs(a.work, exist_ok=True)
    open(os.path.join(a.work, "radar-e2e.yaml"), "w").write(y)
    c = subprocess.run([a.esphome, "compile", "radar-e2e.yaml"], cwd=a.work, capture_output=True, text=True)
    if c.returncode:
        sys.exit("compile failed:\n" + c.stdout[-1500:] + c.stderr[-1500:])
    program = os.path.join(a.work, ".esphome/build/frl-radar-e2e/.pioenvs/frl-radar-e2e/program")
    log = open(a.out or os.devnull, "w")
    p = subprocess.Popen([program], cwd=a.work, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, bufsize=1)
    lines = []
    import threading
    def rd():
        for ln in p.stdout:
            ln = re.sub(r"\x1b\[[0-9;]*m", "", ln.rstrip("\n"))
            lines.append(ln); log.write(ln + "\n"); log.flush()
    t = threading.Thread(target=rd, daemon=True); t.start()
    time.sleep(2.0)  # program start-up
    data = open(a.replay, "rb").read()
    MAGIC = bytes([2, 1, 4, 3, 6, 5, 8, 7])
    frames, i = [], 0
    while i < len(data):
        n = int.from_bytes(data[i + 12:i + 16], "little"); frames.append(data[i:i + n]); i += n
    for f in frames:
        os.write(master, f)
        time.sleep(a.ms_per_frame / 1000)
    time.sleep(a.lost_wait)  # no more frames: the 5 s stream timeout in the example runs out inside this wait
    os.kill(p.pid, signal.SIGINT)
    try:
        p.wait(timeout=5)
    except subprocess.TimeoutExpired:
        os.kill(p.pid, signal.SIGTERM)
    t.join(timeout=2)
    want = [int(l.split(",")[1]) for l in open(a.expected).read().split("\n") if l]
    got = [int(float(m.group(1))) for ln in lines for m in [re.search(r"'Radar targets' >> ([0-9.]+)", ln)] if m]
    ok = got == want
    print("frames written %d, count lines published %d, expected %d, equal in order: %s" % (len(frames), len(got), len(want), ok))
    if not ok:
        for k, (g, w) in enumerate(zip(got, want)):
            if g != w:
                print("first difference at frame index %d: got %d want %d" % (k, g, w)); break
    z = [ln for ln in lines if "Desk zone" in ln or "Door zone" in ln]
    print("pty write pace %g ms per frame" % a.ms_per_frame)
    print("zone state lines: %d (first: %s)" % (len(z), z[0] if z else "none"))
    # slot 1 against the expected file: x, y within the log's 2-decimal rounding; NaN when the frame has no target
    exp = [l.split(",") for l in open(a.expected).read().split("\n") if l]
    ok_xy = True
    for key in ("x", "y", "distance"):
        vals = [float(m.group(1)) for ln in lines for m in [re.search(r"'Target 1 %s' >> (nan|-?[0-9.]+) m" % key, ln)] if m]
        bad = n_chk = 0
        for v, e in zip(vals, exp):
            if int(e[1]) == 0:
                bad += v == v  # must be nan
            else:
                n_chk += 1
                x, y = float(e[3]), float(e[4])
                want = {"x": x, "y": y, "distance": (x * x + y * y) ** 0.5}[key]
                bad += abs(v - want) > (0.006 if key != "distance" else 0.05)
        extra = vals[len(exp):]  # one more NaN is published when the stream is lost after the replay
        print("slot 1 %s: %d published for %d frames (+%d NaN on stream loss), %d checked against a target, %d outside tolerance" % (
            key, len(vals) - len(extra), len(exp), len(extra), n_chk, bad))
        ok_xy &= len(vals) - len(extra) == len(exp) and bad == 0 and all(v != v for v in extra) and len(extra) <= 1
    ok = ok and ok_xy
    # no frames after the replay: the stream-lost handling must clear occupancy and both zones
    lost = [ln for ln in lines if "Stream lost:" in ln]
    def last(name):
        st = [ln.rsplit(">>", 1)[1].strip() for ln in lines if "'%s' >>" % name in ln]
        return st[-1] if st else "none"
    lost_ok = len(lost) == 1 and last("Radar occupied") == "OFF" and last("Desk zone") == "OFF" and last("Door zone") == "OFF"
    print("after the last frame, %g s with no data: stream-lost lines %d, last states: occupied %s, desk zone %s, door zone %s" % (
        a.lost_wait, len(lost), last("Radar occupied"), last("Desk zone"), last("Door zone")))
    ok = ok and lost_ok
    sys.exit(0 if ok else 1)


if __name__ == "__main__":
    main()
