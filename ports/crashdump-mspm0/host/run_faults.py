#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-3-Clause
"""Flash the example, then fault it on purpose over the UART, 4 faults x 3 runs, decode every record against the ELF, save raw logs.

  PROBE_SERIAL=<probe serial> python3 tools/frl/lock.py exec --serial <probe serial> -- \
      python3 ports/crashdump-mspm0/host/run_faults.py --elf out-crashdump/crashdump/crashdump.out --logs ports/crashdump-mspm0/logs [--no-flash]

Per fault and run it checks: (1) the board prints BOOT and a CD1: line after the fault, (2) the CRC is good and the kind is a fault,
(3) the decoder names the expected function through pc or lr, (4) the file:line is the line marked FAULT_LINE_n in board/main.c.
Fault 4 (stack overflow) is also reported as "caught", "record with SP flags" or "no record (lockup?)": the hardware may lock up when
the exception frame cannot be stacked; the script then tries xds110reset and counts the run as a miss.
Prints one line per run and a total 'hits N of M'. Serial port: /dev/cu.usbmodem<serial>1 (UART0 at 115200)."""
import argparse
import fcntl
import os
import re
import shutil
import struct
import subprocess
import sys
import termios
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import crashdump_decode as cd  # noqa: E402

REPO = os.path.abspath(os.path.join(HERE, "..", "..", ".."))
EXPECT = {"1": "fault_null_call", "2": "fault_unaligned", "3": "fault_undefined", "4": "fault_recurse"}


class Console:
    def __init__(self, port):
        self.fd = os.open(port, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)   # held open the whole run
        a = termios.tcgetattr(self.fd)
        a[0] = 0; a[1] = 0; a[2] = termios.CS8 | termios.CREAD | termios.CLOCAL; a[3] = 0
        termios.tcsetattr(self.fd, termios.TCSANOW, a)
        fcntl.ioctl(self.fd, 0x80045402, struct.pack("i", 115200))
        self.buf = b""

    def pump(self, secs):
        end = time.monotonic() + secs
        while time.monotonic() < end:
            try:
                d = os.read(self.fd, 4096)
                if d:
                    self.buf += d
            except BlockingIOError:
                time.sleep(0.01)

    def wait_for(self, pattern, timeout):
        end = time.monotonic() + timeout
        while time.monotonic() < end:
            m = re.search(pattern, self.buf)
            if m:
                return m
            self.pump(0.05)
        return None

    def send(self, c):
        os.write(self.fd, c.encode())


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--elf", required=True)
    ap.add_argument("--logs", required=True)
    ap.add_argument("--no-flash", action="store_true")
    ap.add_argument("--runs", type=int, default=3)
    a = ap.parse_args()
    serial = os.environ.get("PROBE_SERIAL")
    if not serial:
        sys.exit("set PROBE_SERIAL to the probe's serial number")
    port = "/dev/cu.usbmodem%s1" % serial
    if not a.no_flash:
        r = subprocess.run([os.path.join(REPO, "mspm0l2228", "bench", "dsflash.sh"), a.elf], capture_output=True, text=True)
        if r.returncode:
            sys.exit("flash failed: " + r.stdout[-300:] + r.stderr[-300:])
    marks = {}
    for i, l in enumerate(open(os.path.join(HERE, "..", "board", "main.c")).read().splitlines(), 1):
        m = re.search(r"FAULT_LINE_(\d)", l)
        if m:
            marks[m.group(1)] = i
    con = Console(port)
    os.makedirs(a.logs, exist_ok=True)
    hits = total = 0
    for run in range(1, a.runs + 1):
        log = open(os.path.join(a.logs, "faults-run%d.txt" % run), "w")
        for f in "1234":
            total += 1
            con.buf = b""
            if not con.wait_for(rb"READY", 5):
                con.send("?")
            if not con.wait_for(rb"READY|STATE", 10):
                log.write("fault %s: board silent before the fault\n" % f)
                print("run %d fault %s: MISS board silent" % (run, f))
                continue
            con.buf = b""
            con.send(f)
            got = con.wait_for(rb"CD1:[0-9a-f]+\r?\n", 8)
            ok, why = False, ""
            if not got:
                why = "no record in 8 s (lockup?)"
                tool = shutil.which("xds110reset")
                if tool:
                    subprocess.run([tool, "-s", serial, "-a", "toggle", "-d", "200"], capture_output=True)
                    con.pump(2)
            else:
                con.wait_for(rb"CYC \d+", 3)
                con.wait_for(rb"READY", 3)
                text = con.buf.decode("latin1")
                try:
                    d = cd.decode(text, a.elf)
                    names = [(d[k] or {}).get("function") for k in ("pc", "lr")]
                    lines = [(d[k] or {}).get("line") or "" for k in ("pc", "lr")]
                    name_ok = EXPECT[f] in names
                    line_ok = any(l.endswith("main.c:%d" % marks[f]) for l in lines)
                    ok = d["record"]["crc_ok"] and d["record"]["kind"] in (1, 2) and name_ok and line_ok
                    why = "pc=%s lr=%s flags=%s cycles=%s" % (names[0], names[1], ",".join(d["flags"]), re.search(r"CYC (\d+)", text).group(1) if re.search(r"CYC (\d+)", text) else "?")
                    if not name_ok:
                        why += " (function not named)"
                    elif not line_ok:
                        why += " (line differs: %s, wanted main.c:%d)" % (lines, marks[f])
                except cd.DecodeError as e:
                    why = "decode error: %s" % e
            hits += ok
            msg = "run %d fault %s %s: %s" % (run, f, "HIT" if ok else "MISS", why)
            print(msg)
            log.write(msg + "\n" + con.buf.decode("latin1") + "\n--\n")
        log.close()
    print("hits %d of %d" % (hits, total))


if __name__ == "__main__":
    main()
