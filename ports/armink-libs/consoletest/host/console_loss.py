#!/usr/bin/env python3
"""Count the console lines the host loses after a reset of the LP-MSPM0G3519. Standard library only.
  FRL_PROBE=<probe serial> python3 -I host/console_loss.py --runs 20 --mode hold --delay 0 --log logs/x.txt
The firmware (main.c) prints `N <n>` for n = 0..499 every 10 ms, starting START_DELAY_MS after reset, then `END <delay>`.
Each run: pulse the board's reset line with TI's xds110reset, read until END or 9 s. mode hold = the serial port stays open across the reset;
mode reopen = the port is closed before the reset and opened again right after xds110reset returns. Logs, per run: lines seen, the missing
numbers, the time of the first byte after the reset command returned, and garbled lines (a line that is not `N ddd`)."""
import argparse, os, re, select, subprocess, sys, termios, time
ap = argparse.ArgumentParser()
ap.add_argument("--runs", type=int, default=20); ap.add_argument("--mode", choices=["hold", "reopen"], default="hold")
ap.add_argument("--delay", type=int, default=0); ap.add_argument("--log", required=True)
ap.add_argument("--xr", default="/Applications/ti/ccs2101/ccs/ccs_base/common/uscif/xds110/xds110reset")
a = ap.parse_args()
SER = os.environ["FRL_PROBE"]; PORT = f"/dev/cu.usbmodem{SER}1"
def opn():
    fd = os.open(PORT, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK); at = termios.tcgetattr(fd)
    at[0] = 0; at[1] = 0; at[2] = termios.CS8 | termios.CREAD | termios.CLOCAL; at[3] = 0; at[4] = at[5] = termios.B115200
    termios.tcsetattr(fd, termios.TCSANOW, at); return fd
def rd(fd, t):
    if select.select([fd], [], [], t)[0]:
        try: return os.read(fd, 4096)
        except OSError: return b""
    return b""
log = open(a.log, "w")
def out(s): print(s, flush=True); log.write(s + "\n"); log.flush()
out(f"console loss: mode={a.mode} delay={a.delay} ms runs={a.runs}")
fd = opn(); tot_missing = 0; runs_with_loss = 0; allmiss = []
for r in range(a.runs):
    time.sleep(1.0)
    if a.mode == "hold":
        while rd(fd, 0.05): pass
    else:
        while rd(fd, 0.05): pass
        os.close(fd)
    t0 = time.time()
    subprocess.run([a.xr, "-a", "toggle", "-d", "200", "-s", SER], capture_output=True)
    t1 = time.time()
    if a.mode == "reopen":
        for _ in range(50):
            try: fd = opn(); break
            except OSError: time.sleep(0.02)
        t2 = time.time()
    else: t2 = t1
    buf = b""; first = None
    while time.time() - t2 < 9.0:
        d = rd(fd, 0.1)
        if d:
            if first is None: first = time.time() - t1
            buf += d
        if b"END " in buf: break
    txt = buf.decode("latin1"); seen = set(); garbled = []
    for l in txt.split("\n"):
        l = l.strip("\r")
        m = re.fullmatch(r"N (\d{3})", l)
        if m: seen.add(int(m.group(1)))
        elif l and not l.startswith("END "): garbled.append(l[:20])
    miss = [n for n in range(500) if n not in seen]
    tot_missing += len(miss); runs_with_loss += bool(miss); allmiss += miss
    def rng(v):
        o = []; i = 0
        while i < len(v):
            j = i
            while j + 1 < len(v) and v[j + 1] == v[j] + 1: j += 1
            o.append(str(v[i]) if i == j else f"{v[i]}-{v[j]}"); i = j + 1
        return ",".join(o) or "-"
    out(f"run {r+1} seen={len(seen)} missing={len(miss)} [{rng(miss)}] first_byte_after_reset_ms={'-' if first is None else '%.0f' % (first*1000)} reset_cmd_ms={(t1-t0)*1000:.0f} garbled={len(garbled)} {garbled[:3]}")
out(f"SUMMARY mode={a.mode} delay={a.delay} runs={a.runs} runs_with_loss={runs_with_loss} total_missing={tot_missing} missing_numbers_lt_5={sum(1 for n in allmiss if n < 5)} of {tot_missing}")
