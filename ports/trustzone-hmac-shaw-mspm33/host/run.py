#!/usr/bin/env python3
"""Capture one run of the TrustZone port from the probe's serial port and check it.
   python3 ports/trustzone-mspm33/host/run.py --port /dev/cu.usbmodem<probe serial>1 --probe <probe serial> --log logs/run1.log
Holds the serial port open, resets the board with xds110reset (toggle), reads until "TZ DONE" or the timeout, writes the log,
then checks every CHK line, the SUMMARY line, and recomputes each printed HMAC tag on the host from the key."""
import argparse, hashlib, hmac, os, re, subprocess, sys, time
import serial
sys.path.insert(0, os.path.dirname(__file__))
import keygen

XDS = os.environ.get("XDS110RESET", "xds110reset")   # set XDS110RESET to the xds110reset binary in your CCStudio install

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--port", required=True); ap.add_argument("--probe", required=True)
    ap.add_argument("--log", required=True); ap.add_argument("--timeout", type=float, default=12)
    ap.add_argument("--noreset", action="store_true"); ap.add_argument("--regrade", action="store_true", help="grade an existing log, touch no board")
    a = ap.parse_args()
    t0 = time.time()
    if a.regrade:
        grade(open(a.log).read(), t0); return
    s = serial.Serial(a.port, 115200, timeout=0.1)
    s.reset_input_buffer()
    if not a.noreset:
        r = subprocess.run([XDS, "-s", a.probe, "-a", "toggle", "-d", "200"], capture_output=True, text=True)
        print("reset rc", r.returncode, (r.stdout + r.stderr).strip()[:200])
    buf = b""
    while time.time() - t0 < a.timeout:
        buf += s.read(512)
        if b"refused: halt" in buf or b"ATTACK NOT STOPPED" in buf: time.sleep(0.3); buf += s.read(512); break
    s.close()
    text = buf.decode("ascii", "replace").replace("\r", "")
    os.makedirs(os.path.dirname(os.path.abspath(a.log)), exist_ok=True)
    open(a.log, "w").write(text)
    grade(text, t0)

def grade(text, t0):
    lines = text.splitlines()
    chk = [l for l in lines if l.startswith("CHK ")]
    passes = sum(" PASS " in l for l in chk)
    # host side: recompute each printed tag
    tag_ok = tag_n = 0
    for l in lines:
        m = re.match(r"CHK \d+ (PASS|FAIL) hmac_len(\d+)(?: r=\d+)? tag=([0-9a-f]{64})", l)
        if m:
            tag_n += 1
            tag_ok += (bytes.fromhex(m.group(3)) == keygen.tag(int(m.group(2))))
    summ = [l for l in lines if l.startswith("SUMMARY")]
    print("checks printed", len(chk), "pass", passes, "| host recomputed tags ok", tag_ok, "of", tag_n, "|", summ[-1] if summ else "NO SUMMARY", "|", "done" if "TZ DONE PASS" in text else "NOT DONE PASS")
    # the attack: branch to a secure non-gateway address. Graded by the host: the refused line must come after the ATTACK line,
    # nothing may follow it, and the key bytes (hex) must appear nowhere in the log.
    tail = text.split("ATTACK branch_to_secure_non_gateway", 1)[-1]
    refused = "ATTACK" in text and [x.strip() for x in tail.splitlines() if x.strip()][1:] == ["SECURE FAULT refused: halt"] and "NOT STOPPED" not in text
    print("attack refused and halted:", refused, "| key in log:", keygen.KEY.hex() in text)
    ok = bool(summ) and "TZ DONE PASS" in text and passes == len(chk) and tag_n == 5 and tag_ok == 5 and refused and keygen.KEY.hex() not in text
    print("RUN", "OK" if ok else "FAILED", "in %.1f s" % (time.time() - t0))
    sys.exit(0 if ok else 1)

if __name__ == "__main__":
    main()
