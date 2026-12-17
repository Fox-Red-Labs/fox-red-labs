#!/usr/bin/env python3
"""Compare the frame CRC the LP-MSPM0G3519 prints with the one LVGL built on the Mac prints for the same scene and lv_conf.h.
  python3 ports/lvgl-mspm0/host/lvgl_host.py --probe <serial> [--runs 3] [--frames 5] [--no-flash]
Needs pyserial. Each run flashes out/lvgl_ram.out with `frl flash` (a fresh boot), then reads the console
(/dev/cu.usbmodem<serial>1, 115200) held open in this process until it has N frame lines. A frame passes when its
CRC equals the Mac build's and its byte count is 64,800. Prints pass counts and the timing fields. Raw lines go to --log."""
import argparse, re, subprocess, sys, time, pathlib
import serial

HERE = pathlib.Path(__file__).resolve().parent.parent
REPO = HERE.parent.parent
LINE = re.compile(r"LVGLRAM n=(\d+) crc=([0-9A-F]{8}) bytes=(\d+) first_us=(\d+) render_us=(\d+) flush=(\d+) crc_us=(\d+) batch10_us=(\d+)")


def host_crc():
    exe = HERE / "out/host/host_render"
    if not exe.exists():
        subprocess.run([str(HERE / "host/build_host.sh")], check=True, stdout=subprocess.DEVNULL)
    out = subprocess.run([str(exe)], check=True, capture_output=True, text=True).stdout
    m = re.search(r"HOST crc=([0-9A-F]{8}) bytes=(\d+)", out)
    return m.group(1), int(m.group(2))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--probe", required=True)
    ap.add_argument("--runs", type=int, default=3)
    ap.add_argument("--frames", type=int, default=5)
    ap.add_argument("--image", default=str(HERE / "out/lvgl_ram.out"))
    ap.add_argument("--no-flash", action="store_true")
    ap.add_argument("--log")
    a = ap.parse_args()
    ref, nbytes = host_crc()
    print(f"host reference: crc={ref} bytes={nbytes}")
    port = f"/dev/cu.usbmodem{a.probe}1"
    log = open(a.log, "w") if a.log else None
    total_ok = total = 0
    for run in range(1, a.runs + 1):
        if not a.no_flash:
            r = subprocess.run(["python3", str(REPO / "tools/frl/frl.py"), "flash", "--board", "mspm0g3519",
                                "--image", a.image, "--probe", a.probe], capture_output=True, text=True, timeout=180)
            if log: log.write(f"# run {run} flash exit {r.returncode}\n")
            if r.returncode != 0:
                print(f"run {run}: flash failed (exit {r.returncode}): {r.stdout[-300:]}{r.stderr[-300:]}"); return 1
        s = serial.Serial(port, 115200, timeout=0.5)
        buf, got, t0 = b"", [], time.time()
        while len(got) < a.frames and time.time() - t0 < 30 + 3 * a.frames:
            buf += s.read(512)
            while b"\n" in buf:
                ln, buf = buf.split(b"\n", 1)
                t = ln.decode(errors="replace").strip()
                if log: log.write(t + "\n")
                m = LINE.search(t)
                if m: got.append(m.groups() + (time.time(), len(t) + 2))
        s.close()
        ok = sum(1 for g in got if g[1] == ref and int(g[2]) == nbytes)
        total_ok += ok; total += a.frames
        first = got[0][3] if got else "-"
        rend = ",".join(g[4] for g in got)
        chk = ""
        if len(got) > 1:   # second way: the Mac's clock against the board's sum of render, crc, ten renders, print and the 1 s wait
            e = []
            for g0, g1 in zip(got, got[1:]):
                exp = 1.0 + (int(g1[4]) + int(g1[6]) + int(g1[7])) / 1e6 + g1[9] * 10 / 115200
                e.append((g1[8] - g0[8]) / exp)
            # line fit (least squares, host time against the board's own expected elapsed time) over the whole capture
            xs, tot = [0.0], 0.0
            for g1 in got[1:]:
                tot += 1.0 + (int(g1[4]) + int(g1[6]) + int(g1[7])) / 1e6 + g1[9] * 10 / 115200; xs.append(tot)
            ys = [g[8] - got[0][8] for g in got]; mx = sum(xs) / len(xs); my = sum(ys) / len(ys)
            slope = sum((x - mx) * (y - my) for x, y in zip(xs, ys)) / sum((x - mx) ** 2 for x in xs)
            chk = f" mac_clock/board_clock={sum(e)/len(e):.4f} fit_slope={slope:.5f} span_s={ys[-1]:.0f}"
        print(f"run {run}: {ok} of {a.frames} frames match crc={ref}; first_frame_us={first} render_us=[{rend}] flush_calls={got[0][5] if got else '-'} batch10_us={got[-1][7] if got else '-'}{chk}")
    print(f"TOTAL {total_ok} of {total} frames match the Mac render ({'PASS' if total_ok == total and total else 'FAIL'})")
    return 0 if total_ok == total and total else 1


if __name__ == "__main__":
    sys.exit(main())
