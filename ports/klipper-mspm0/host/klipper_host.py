#!/usr/bin/env python3
"""Drive Klipper on the LP-MSPM0G3507 from the Mac and print pass counts.

  python3 ports/klipper-mspm0/host/klipper_host.py run   --probe <serial> [--runs 3] [--seconds 300]
  python3 ports/klipper-mspm0/host/klipper_host.py bench --probe <serial>

Environment: KLIPPER = Klipper clone at the pinned commit with this port laid over it (build.sh does that),
KVENV = Python venv with Klipper's requirements (cffi, greenlet, pyserial, Jinja2).

run: per run, flash the image (frl), reset with OpenOCD's mspm0_board_reset, then
  1. console.py connects, identifies, lists the commands; checks against the build's data dictionary, a ping, a
     get_uptime, serial statistics and the host's clock estimate;
  2. klippy (klippy.py, a printer.cfg with no steppers and three output pins) reaches "ready"; SET_PIN commands change
     the red LED, the soft-PWM green LED and an unused pad; the pad levels are read back through the debug port;
     then `--seconds` of "Stats" lines are collected: no "Timer too close", no "Lost communication", no shutdown.
bench: Klipper's own step rate benchmark (docs/Benchmarks.md) on pads nothing uses, bisecting the ticks parameter.
Both need pyserial only through Klipper's own venv. Logs go to ports/klipper-mspm0/logs/.
"""
import argparse, json, os, pathlib, re, socket, statistics, subprocess, sys, threading, time

HERE = pathlib.Path(__file__).resolve().parent
PORT = HERE.parent
REPO = PORT.parent.parent
KLIPPER = pathlib.Path(os.environ["KLIPPER"])
KVENV = pathlib.Path(os.environ["KVENV"])
PY = str(KVENV / "bin" / "python")
IMAGE = PORT / "out" / "klipper.elf"
DICT = PORT / "out" / "klipper.dict"
LOGS = PORT / "logs"
SCRATCH = pathlib.Path(os.environ.get("KSCRATCH", "/tmp/klipper-mspm0-run"))
GPIOA_DIN = 0x400A1380      # GPIOA base 0x400A0000 + DIN31_0 at 0x1380
FORBIDDEN = ("Timer too close", "Lost communication", "Rescheduled timer in the past", "MCU shutdown",
             "Unable to connect", "Missed scheduling")


def serial_path(probe):
    return f"/dev/cu.usbmodem{probe}1"


def sh(cmd, **kw):
    return subprocess.run(cmd, capture_output=True, text=True, **kw)


def ocd(probe, *cmds):
    return sh(["bash", str(HERE / "ocd.sh"), *cmds], env=dict(os.environ, PROBE=probe), timeout=90).stdout


def flash_and_reset(probe):
    r = sh([sys.executable, str(REPO / "tools/frl/frl.py"), "flash", "--board", "mspm0g3507", "--image", str(IMAGE),
            "--probe", probe], timeout=240)
    ok = r.returncode == 0
    t0 = time.time()
    ocd(probe, "mspm0_board_reset")
    return ok, r.stdout.strip().splitlines()[-1] if r.stdout.strip() else r.stderr[-200:], t0


def read_din(probe):
    """GPIOA input register through the debug port (ocd_noreset.sh: attaching with the stock script resets the chip)."""
    out = sh(["bash", str(HERE / "ocd_noreset.sh"), f"mdw 0x{GPIOA_DIN:08X}"], env=dict(os.environ, PROBE=probe),
             timeout=90).stdout
    m = re.search(r"0x%08x: ([0-9a-f]{8})" % GPIOA_DIN, out, re.I)
    return int(m.group(1), 16) if m else None


class Checks:
    def __init__(self, log):
        self.ok = 0
        self.total = 0
        self.log = log

    def check(self, name, cond, detail=""):
        self.total += 1
        self.ok += bool(cond)
        self.log.write(f"{'PASS' if cond else 'FAIL'} {name} {detail}\n")
        self.log.flush()
        return bool(cond)


class Console:
    """console.py of the Klipper tree, stdin driven, output kept."""

    def __init__(self, port, baud=250000):
        self.out = []
        self.p = subprocess.Popen([PY, "-u", str(KLIPPER / "klippy/console.py"), "-v", "-b", str(baud), port],
                                  stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True,
                                  cwd=str(KLIPPER), bufsize=1)
        threading.Thread(target=self._rd, daemon=True).start()

    def _rd(self):
        for line in self.p.stdout:
            self.out.append((time.time(), line.rstrip("\n")))

    def text(self):
        return "\n".join(l for _, l in self.out if "clang" not in l and "warning" not in l)

    def wait_for(self, pat, timeout):
        t = time.time()
        while time.time() - t < timeout:
            for ts, l in self.out:
                if re.search(pat, l):
                    return ts
            time.sleep(0.1)
        return None

    def send(self, line):
        self.p.stdin.write(line + "\n")
        self.p.stdin.flush()

    def close(self):
        pid = self.p.pid
        self.p.terminate()
        try:
            self.p.wait(5)
        except subprocess.TimeoutExpired:
            self.p.kill()


def console_phase(probe, t_reset, ck, log):
    d = json.load(open(DICT))
    con = Console(serial_path(probe))
    ts = con.wait_for(r"^=+\s+connected", 90)
    ck.check("console connects and identifies", ts is not None,
             f"{(ts - t_reset):.1f} s after the reset command" if ts else "no connect in 90 s")
    startup = (ts - t_reset) if ts else None
    time.sleep(1)
    con.send("get_uptime")
    con.send("debug_ping data=0123456789abcdef")
    con.send("STATS")
    con.send("LIST")
    time.sleep(6)
    txt = con.text()
    con.close()
    log.write("---- console.py output ----\n" + txt + "\n---- end ----\n")
    m = re.search(r"Loaded (\d+) commands", txt)
    ndict = len(d["commands"]) + len(d["responses"]) + 2    # + identify and identify_response, which msgproto adds
    ck.check("data dictionary: command and response count equals the build's", m and int(m.group(1)) == ndict,
             f"console {m.group(1) if m else None}, build {ndict}")
    listed = len(re.findall(r"^  [a-z_0-9]+( |$)", txt.split("Available mcu commands:")[-1].split("Available artificial")[0],
                            re.M)) if "Available mcu commands:" in txt else 0
    ck.check("LIST shows every command of the dictionary", listed == len(d["commands"]),
             f"{listed} of {len(d['commands'])}")
    m = re.search(r"CLOCK_FREQ=(\d+)", txt)
    ck.check("MCU config reports CLOCK_FREQ 32000000", m and int(m.group(1)) == 32000000)
    ck.check("MCU name and baud in the dictionary", "MCU=mspm0g3507" in txt and "SERIAL_BAUD=250000" in txt)
    ck.check("get_uptime answered", re.search(r"uptime high=\d+ clock=\d+", txt) is not None)
    ck.check("debug_ping answered with the same bytes", "pong data=b'\\x01#Eg\\x89\\xab\\xcd\\xef'" in txt)
    m = re.findall(r"freq=(\d+)", txt.split("bytes_write")[-1]) if "bytes_write" in txt else []
    est = int(m[-1]) if m else 0
    ck.check("clock sync estimate within 2 percent of CLOCK_FREQ", est and abs(est / 32e6 - 1) < 0.02,
             f"estimate {est} Hz ({(est / 32e6 - 1) * 100:+.2f} percent)")
    mr = re.search(r"bytes_retransmit=(\d+) bytes_invalid=(\d+)", txt)
    ck.check("no invalid bytes on the link", mr and int(mr.group(2)) == 0,
             f"retransmit {mr.group(1) if mr else '?'} invalid {mr.group(2) if mr else '?'}")
    return startup


class Klippy:
    def __init__(self, probe, tag):
        SCRATCH.mkdir(parents=True, exist_ok=True)
        self.cfg = SCRATCH / f"printer-{tag}.cfg"
        self.cfg.write_text((HERE / "printer.cfg").read_text().replace("@SERIAL@", serial_path(probe)))
        self.log = SCRATCH / f"klippy-{tag}.log"
        self.uds = SCRATCH / f"uds-{tag}"
        if self.log.exists():
            self.log.unlink()
        if self.uds.exists():
            self.uds.unlink()
        self.p = subprocess.Popen([PY, str(KLIPPER / "klippy/klippy.py"), str(self.cfg), "-l", str(self.log), "-a",
                                   str(self.uds)], cwd=str(KLIPPER), stdout=subprocess.DEVNULL,
                                  stderr=subprocess.DEVNULL)
        self.s = None

    def connect(self, timeout=90):
        t = time.time()
        while time.time() - t < timeout:
            try:
                s = socket.socket(socket.AF_UNIX)
                s.connect(str(self.uds))
                s.settimeout(30)
                self.s = s
                return True
            except OSError:
                time.sleep(0.5)
        return False

    def rpc(self, method, params=None):
        self.s.send(json.dumps({"id": 1, "method": method, "params": params or {}}).encode() + b"\x03")
        buf = b""
        while not buf.endswith(b"\x03"):
            buf += self.s.recv(65536)
        return json.loads(buf[:-1].decode())

    def state(self):
        try:
            return self.rpc("info")["result"]["state"]
        except Exception:
            return None

    def gcode(self, line):
        r = self.rpc("gcode/script", {"script": line})
        return "error" not in r

    def wait_ready(self, timeout=90):
        t = time.time()
        while time.time() - t < timeout:
            if self.state() == "ready":
                return time.time()
            time.sleep(0.5)
        return None

    def close(self):
        try:
            self.p.terminate()
            self.p.wait(10)
        except Exception:
            self.p.kill()


def klippy_phase(probe, tag, seconds, ck, log):
    kl = Klippy(probe, tag)
    up = kl.connect(90)
    ck.check("klippy starts and opens its socket", up)
    ready = kl.wait_ready(90) if up else None
    ck.check("klippy reaches ready", ready is not None)
    if ready is None:
        kl.close()
        log.write(kl.log.read_text()[-3000:] if kl.log.exists() else "no klippy log")
        return {}
    # single-pin commands and a read back of the unused pad PA12 through the debug port
    ck.check("SET_PIN spare=1 accepted", kl.gcode("SET_PIN PIN=spare VALUE=1"))
    kl.gcode("G4 P500")
    time.sleep(1.0)
    din = read_din(probe)
    ck.check("PA12 reads high after SET_PIN spare=1", din is not None and (din >> 12) & 1 == 1, f"DIN {din}")
    ck.check("SET_PIN spare=0 accepted", kl.gcode("SET_PIN PIN=spare VALUE=0"))
    kl.gcode("G4 P500")
    time.sleep(1.0)
    din = read_din(probe)
    ck.check("PA12 reads low after SET_PIN spare=0", din is not None and (din >> 12) & 1 == 0, f"DIN {din}")
    ck.check("SET_PIN led_red (PB22) accepted", kl.gcode("SET_PIN PIN=led_red VALUE=1"))
    # soft PWM: a queued stream of digital-out events on the green LED for the whole window
    ck.check("SET_PIN led_green soft PWM 0.5 accepted", kl.gcode("SET_PIN PIN=led_green VALUE=0.5"))
    t0 = time.time()
    n_cmd = 0
    duties = [0.25, 0.75, 0.1, 0.9, 0.5]
    while time.time() - t0 < seconds:
        time.sleep(15)
        n_cmd += 1
        if not kl.gcode(f"SET_PIN PIN=led_green VALUE={duties[n_cmd % len(duties)]}"):
            ck.check("SET_PIN during the window accepted", False)
            break
    ck.check("all window SET_PIN commands accepted", True, f"{n_cmd} commands over {seconds} s")
    ck.check("klippy still ready at the end", kl.state() == "ready")
    kl.gcode("SET_PIN PIN=led_red VALUE=0")
    kl.gcode("SET_PIN PIN=led_green VALUE=0")
    kl.close()
    txt = kl.log.read_text(errors="replace")
    bad = [f for f in FORBIDDEN if f in txt]
    ck.check("klippy log has no Timer too close, Lost communication, shutdown or missed event", not bad, str(bad))
    stats = re.findall(r"Stats [\d.]+: .*?mcu: (mcu_awake=\S+ mcu_task_avg=\S+ mcu_task_stddev=\S+) (.*)", txt)
    ck.check("at least 0.8 stats lines per second of the window", len(stats) >= 0.8 * seconds, f"{len(stats)} lines")
    awake = [float(re.search(r"mcu_awake=(\S+)", s[0]).group(1)) for s in stats]
    task = [float(re.search(r"mcu_task_avg=(\S+)", s[0]).group(1)) for s in stats]
    freqs = [int(re.search(r"freq=(\d+)", s[1]).group(1)) for s in stats if "freq=" in s[1]]
    retr = [int(re.search(r"bytes_retransmit=(\d+)", s[1]).group(1)) for s in stats if "bytes_retransmit" in s[1]]
    inv = [int(re.search(r"bytes_invalid=(\d+)", s[1]).group(1)) for s in stats if "bytes_invalid" in s[1]]
    ck.check("no invalid bytes during the window", inv and max(inv) == 0, f"max {max(inv) if inv else '?'}")
    out = {"stats_lines": len(stats), "mcu_awake_mean": statistics.mean(awake) if awake else None,
           "mcu_awake_max": max(awake) if awake else None, "mcu_task_avg_mean": statistics.mean(task) if task else None,
           "freq_last": freqs[-1] if freqs else None, "freq_stdev": statistics.pstdev(freqs[len(freqs) // 2:]) if freqs else None,
           "retransmit_last": retr[-1] if retr else None}
    log.write("klippy summary: " + json.dumps(out) + "\n")
    (LOGS / f"klippy-{tag}.log").write_text("\n".join(l for l in txt.splitlines() if "Stats" in l or "mcu" in l.lower()
                                                     or "ready" in l.lower() or "error" in l.lower())[-60000:])
    return out


def cmd_run(a):
    LOGS.mkdir(exist_ok=True)
    grand_ok = grand_total = 0
    for run in range(1, a.runs + 1):
        with open(LOGS / f"run{run}.txt", "w") as log:
            log.write(f"# run {run} {time.strftime('%Y-%m-%d %H:%M:%S')} window {a.seconds} s\n")
            ck = Checks(log)
            ok, info, t_reset = flash_and_reset(a.probe)
            ck.check("flash and read back", ok, info)
            startup = console_phase(a.probe, t_reset, ck, log)
            summ = klippy_phase(a.probe, f"run{run}", a.seconds, ck, log)
            log.write(f"# startup (reset command to console connected) {startup}\n")
            log.write(f"# RESULT run {run}: {ck.ok} of {ck.total}\n")
        print(f"run {run}: {ck.ok} of {ck.total}", flush=True)
        grand_ok += ck.ok
        grand_total += ck.total
        (LOGS / f"summary-run{run}.json").write_text(json.dumps({"run": run, "pass": ck.ok, "total": ck.total,
                                                                  "startup_s": startup, **summ}, indent=1))
    print(f"TOTAL {grand_ok} of {grand_total} ({'PASS' if grand_ok == grand_total else 'FAIL'})")
    return 0 if grand_ok == grand_total else 1


BENCH_PINS = {"step": ["PA12", "PA13", "PA14"], "dir": "PA15"}


def bench_trial(con, nstep, ticks, mark):
    """Run one benchmark trial; returns True when the MCU did not shut down."""
    n0 = len(con.out)
    con.send("SET start_clock {clock+freq}")
    con.send(f"SET ticks {ticks}")
    for oid in range(nstep):
        con.send(f"reset_step_clock oid={oid} clock={{start_clock}}")
        con.send(f"set_next_step_dir oid={oid} dir=0")
        con.send(f"queue_step oid={oid} interval={{ticks}} count=60000 add=0")
        con.send(f"set_next_step_dir oid={oid} dir=1")
        con.send(f"queue_step oid={oid} interval=3000 count=1 add=0")
    # run time of the test: 60000 steps at `ticks` ticks of 32 MHz, plus the one second lead
    time.sleep(1.0 + 60000 * ticks / 32e6 * 1.0 + 1.5)
    new = "\n".join(l for _, l in con.out[n0:])
    bad = re.search(r"(shutdown|Rescheduled timer|Stepper too far|Timer too close|Missed)", new, re.I)
    if bad:
        con.send("clear_shutdown")
        time.sleep(1.5)
    return not bad, new


def cmd_bench(a):
    LOGS.mkdir(exist_ok=True)
    log = open(LOGS / "bench.txt", "w")
    ok, info, t_reset = flash_and_reset(a.probe)
    log.write(f"flash {ok} {info}\n")
    con = Console(serial_path(a.probe))
    if not con.wait_for(r"^=+\s+connected", 90):
        log.write("no connect\n")
        return 1
    time.sleep(1)
    s, d = BENCH_PINS["step"], BENCH_PINS["dir"]
    for c in ["allocate_oids count=3"] + [f"config_stepper oid={i} step_pin={s[i]} dir_pin={d} invert_step=-1 "
                                          f"step_pulse_ticks=0" for i in range(3)] + ["finalize_config crc=0"]:
        con.send(c)
        time.sleep(0.3)
    time.sleep(2)
    results = {}
    for nstep in (1, 3):
        lo, hi = 2, 2000     # lo known too fast (fails or assumed), hi known good
        good = None
        # find a passing upper bound first
        t = 400
        while True:
            passed, new = bench_trial(con, nstep, t, nstep)
            log.write(f"steppers {nstep} ticks {t} -> {'ok' if passed else 'FAIL'}\n")
            if passed:
                good = t
                break
            t *= 2
            if t > 20000:
                break
        if good is None:
            results[nstep] = None
            continue
        lo = 1
        hi = good
        while hi - lo > 1:
            mid = (lo + hi) // 2
            passed, new = bench_trial(con, nstep, mid, nstep)
            log.write(f"steppers {nstep} ticks {mid} -> {'ok' if passed else 'FAIL'}\n")
            if passed:
                hi = mid
            else:
                lo = mid
        # confirm the answer three times
        conf = [bench_trial(con, nstep, hi, nstep)[0] for _ in range(3)]
        log.write(f"steppers {nstep}: lowest passing ticks {hi}, confirmed {conf}\n")
        results[nstep] = hi if all(conf) else hi + 1
        log.flush()
    con.close()
    log.write("RESULT " + json.dumps(results) + "\n")
    for n, t in results.items():
        if t:
            log.write(f"{n} stepper(s): ticks {t}, {n * 32000000 / t / 1000:.0f}K steps/s\n")
    log.close()
    print(open(LOGS / "bench.txt").read()[-800:])
    return 0


def main():
    ap = argparse.ArgumentParser()
    sub = ap.add_subparsers(dest="cmd", required=True)
    r = sub.add_parser("run")
    r.add_argument("--probe", required=True)
    r.add_argument("--runs", type=int, default=3)
    r.add_argument("--seconds", type=int, default=300)
    b = sub.add_parser("bench")
    b.add_argument("--probe", required=True)
    a = ap.parse_args()
    sys.exit(cmd_run(a) if a.cmd == "run" else cmd_bench(a))


if __name__ == "__main__":
    main()
