#!/usr/bin/env python3
"""Mac-timed clock check, one OpenOCD session per run. The image counts CPU-clock cycles in RAM (cc_res) and runs the frequency clock counter
every 200 ms; the host reads cc_res twice, WINDOW seconds apart, over OpenOCD's Tcl port and timestamps each reply with the Mac's monotonic clock.
  PROBE=<probe serial> OCD=<xPack OpenOCD folder> python3 host/clock_run.py out/clockcheck_c1104.bin out/clockcheck/clockcheck_c1104.map [WINDOW=90] [RUNS=3]
Tcl-port latency is a few ms, about 0.005 percent of a 90 s window."""
import os, re, socket, subprocess, sys, time, pathlib
img, mp = pathlib.Path(sys.argv[1]).resolve(), sys.argv[2]
win = float(sys.argv[3]) if len(sys.argv) > 3 else 90.0; runs = int(sys.argv[4]) if len(sys.argv) > 4 else 3
probe = os.environ["PROBE"]; root = pathlib.Path(os.environ["OCD"]); port = 6670
addr = int(re.search(r"^([0-9a-f]{8})\s+cc_res\b", open(mp).read(), re.M).group(1), 16)
def tcl(s, cmd):
    s.sendall(cmd.encode() + b"\x1a"); b = b""
    while not b.endswith(b"\x1a"): b += s.recv(4096)
    return b[:-1].decode()
def read(s):
    for _ in range(5):
        t0 = time.monotonic(); r = tcl(s, f"mdw 0x{addr:08x} 8"); t1 = time.monotonic()
        w = [int(x, 16) for x in re.findall(r"[0-9a-f]{8}", r.split(":", 1)[1])]
        if w[0] == w[3]: return (t0 + t1) / 2, (t1 - t0), w
    raise SystemExit("inconsistent reads")
for n in range(1, runs + 1):
    p = subprocess.Popen([str(root/"bin"/"openocd"), "-s", str(root/"openocd"/"scripts"), "-c", "gdb port disabled", "-c", "telnet port disabled", "-c", f"tcl port {port}",
        "-f", "interface/xds110.cfg", "-c", f"adapter serial {probe}", "-c", "adapter speed 2500", "-f", "target/ti_mspm0.cfg", "-c", "init",
        "-c", "reset halt", "-c", f"program {img} verify", "-c", "reset run"], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    try:
        for _ in range(100):
            try: s = socket.create_connection(("127.0.0.1", port), timeout=5); break
            except OSError: time.sleep(0.5)
        time.sleep(3)           # the program command finishes before Tcl commands are served; the image has run for a few seconds
        ta, la, wa = read(s); time.sleep(win - 0.2); tb, lb, wb = read(s)
        cyc = lambda w: w[0] * 48000 + (47999 - w[1])
        dc = cyc(wb) - cyc(wa); dt = tb - ta; hz = dc / dt; ppm = (hz / 24e6 - 1) * 1e6
        fcc = wb[2] / wb[4]; ratio = fcc / 32.0
        print(f"run{n}: window {dt:.3f} s, cycles {dc}, SYSOSC {hz:,.0f} Hz ({ppm:+,.0f} ppm vs 24 MHz), latency {la*1000:.1f}/{lb*1000:.1f} ms, "
              f"FCC mean {fcc:.3f} per 32 periods over {wb[4]} runs (last {wb[5]}), ratio {ratio:.3f} (nominal 732.422), implied 32 kHz osc {hz/ratio:,.1f} Hz, load {wb[6]}")
        tcl(s, "shutdown")
    finally:
        try: p.wait(timeout=10)
        except Exception: p.kill()
    time.sleep(1.5)
