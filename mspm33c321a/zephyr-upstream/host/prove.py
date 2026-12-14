#!/usr/bin/env python3
"""prove.py <probe serial> <app name> <zephyr.elf> <seconds> <runs>

Flashes one Zephyr image with frl flash (DSLite write and read-back), then does <runs> proofs. Each proof opens the
probe's back-channel serial port (/dev/cu.usbmodem<serial>1, 115200 baud) and holds it open, resets the board with
xds110reset, captures <seconds> seconds from reset and checks the text against the app's rules below.
Prints one PASS or FAIL line per run and a final count; the raw console text of each run goes to stdout between markers.
The probe is chosen by serial number only.
"""
import os, re, subprocess, sys, time
import serial

REPO = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", ".."))
XDS = "/Applications/ti/ccs2101/ccs/ccs_base/common/uscif/xds110/xds110reset"


def check(app, text):
    """Return (ok, detail) for one capture."""
    if app == "hello_world":
        n = len(re.findall(r"Hello World! lp_mspm33c321a/mspm33c321a", text))
        return n == 1, f"banner x{n} (want 1)"
    if app == "blinky":
        on = len(re.findall(r"LED state: ON", text)); off = len(re.findall(r"LED state: OFF", text))
        seq = re.findall(r"LED state: (ON|OFF)", text)
        alt = all(a != b for a, b in zip(seq, seq[1:]))
        return on >= 3 and off >= 3 and alt, f"ON x{on}, OFF x{off}, alternating {alt} (want >=3 each, alternating)"
    if app == "synchronization":
        seq = re.findall(r"thread_([ab]): Hello World from cpu 0 on lp_mspm33c321a", text)
        alt = all(a != b for a, b in zip(seq, seq[1:]))
        return len(seq) >= 8 and alt and seq[:1] == ["a"], f"{len(seq)} lines, alternating {alt}, first {seq[:1]} (want >=8, a first)"
    if app == "crc":
        okn = len(re.findall(r"verification succeeded", text)); bad = re.search(r"verification failed|not ready|Failed to", text)
        return okn >= 1 and not bad, f"verification succeeded x{okn}, failure text {'yes' if bad else 'no'} (want >=1, none)"
    raise SystemExit(f"no rule for app {app}")


def main():
    serial_no, app, elf, secs, runs = sys.argv[1], sys.argv[2], sys.argv[3], float(sys.argv[4]), int(sys.argv[5])
    t0 = time.time()
    r = subprocess.run([sys.executable, os.path.join(REPO, "tools", "frl", "frl.py"), "flash", "--board", "mspm33c321a",
                        "--image", elf, "--probe", serial_no], capture_output=True, text=True)
    print("FLASH rc=%d %.1fs" % (r.returncode, time.time() - t0)); print((r.stdout + r.stderr)[-600:])
    if r.returncode:
        print("RESULT 0/%d (flash failed)" % runs); sys.exit(1)
    passed = 0
    for i in range(1, runs + 1):
        port = serial.Serial(f"/dev/cu.usbmodem{serial_no}1", 115200, timeout=0.2)
        subprocess.run([XDS, "-s", serial_no, "-a", "toggle", "-d", "200"], capture_output=True)
        end = time.time() + secs; buf = b""
        while time.time() < end:
            buf += port.read(4096)
        port.close()
        text = buf.decode("utf-8", "replace")
        # Text that was already in the port before the reset (the tail of the previous run) is not part of this run:
        # keep only what follows the first boot banner.
        k = text.find("*** Booting Zephyr")
        text = text[k:] if k >= 0 else text
        ok, detail = check(app, text)
        passed += ok
        print(f"--- run {i} console ---\n{text}\n--- end ---")
        print(f"RUN {i}: {'PASS' if ok else 'FAIL'}  {detail}")
        time.sleep(1)
    print(f"RESULT {passed}/{runs}")
    sys.exit(0 if passed == runs else 1)


main()
