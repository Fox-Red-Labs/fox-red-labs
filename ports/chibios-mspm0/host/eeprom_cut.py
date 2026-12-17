#!/usr/bin/env python3
"""Reset-during-write test for the flash EEPROM emulation. Holds the probe's console open, then CUTS times: wait for the boot's "EE WRITE START", wait a random
50 to 1200 ms (the board is inside its write passes), pulse the probe reset line, and read the next boot as far as "EE WRITE START" (INIT and VERIFY lines kept).
A boot that prints nothing within 6 s counts as a hang and ends the test. A last uninterrupted boot runs to "EEPROM DONE".
  python3 host/eeprom_cut.py <probe serial> [cuts] [seed]   -> raw log on stdout, one summary line at the end"""
import random, re, subprocess, sys, time
import serial
XDS110RESET = "/Applications/ti/uniflash_9.6.0/simplelink/imagecreator/bin/xds110reset"
S = sys.argv[1]; CUTS = int(sys.argv[2]) if len(sys.argv) > 2 else 20; rnd = random.Random(int(sys.argv[3]) if len(sys.argv) > 3 else 1)
ser = serial.Serial("/dev/cu.usbmodem%s1" % S, 115200, timeout=0.2)
def log(m): print(m.replace(S, "<probe serial>")); sys.stdout.flush()
def reset(): subprocess.run([XDS110RESET, "-s", S], capture_output=True, text=True, timeout=30)
def read_until(stop, limit):
    """returns (lines, reached) reading until a line containing `stop`"""
    t = time.time(); buf = b""; out = []
    while time.time() - t < limit:
        buf += ser.read(256)
        while b"\n" in buf:
            l, buf = buf.split(b"\n", 1); l = l.decode("ascii", "replace").strip()
            if l: out.append(l)
            if stop in l: return out, True
    return out, False
tot = dict(cuts=0, survived=0, hangs=0, torn=0, ded=0, wrong=0, older=0, bad=0, persist_fail=0)
ser.reset_input_buffer(); reset(); lines, ok = read_until("EE WRITE START", 15)
if not ok: log("# first boot printed nothing: HANG"); print("CUT SUMMARY cuts=0 survived=0 hangs=1"); sys.exit(3)
for l in lines: log("%s" % l)
for i in range(CUTS):
    time.sleep(rnd.uniform(0.1, 1.4)); log("# cut %d" % (i + 1)); tot["cuts"] += 1
    ser.reset_input_buffer(); reset(); lines, ok = read_until("EE WRITE START", 8)
    for l in lines: log(l)
    if not ok: tot["hangs"] += 1; log("# HANG after cut %d: no 'EE WRITE START' within 8 s" % (i + 1)); break
    tot["survived"] += 1
    for l in lines:
        m = re.search(r"torn_skipped=(\d+) ded_nmi=(\d+)", l)
        if m and l.startswith("EE INIT"): tot["torn"] += int(m.group(1)); tot["ded"] += int(m.group(2)); tot["bad"] += int(re.search(r"bad_records=(\d+)", l).group(1))
        m = re.search(r"wrong=(\d+) older_generation=(\d+)", l)
        if m: tot["wrong"] += int(m.group(1)); tot["older"] += int(m.group(2))
        if "PERSIST FAIL" in l: tot["persist_fail"] += 1
if tot["hangs"] == 0:
    time.sleep(1.2); lines, ok = read_until("EEPROM DONE", 60)
    for l in lines: log(l)
    log("# final uninterrupted boot %s" % ("done" if ok else "DID NOT FINISH"))
    tot["final_pass"] = int(any("EE RESULT PASS" in l for l in lines))
print("CUT SUMMARY " + " ".join("%s=%d" % kv for kv in tot.items()))
