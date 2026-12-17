#!/usr/bin/env python3
"""Final L2228 rerun: faults 1-5 x 3 runs, decode against the right ELF and a wrong ELF. Usage: PROBE_SERIAL=.. run_final.py ELF WRONG_ELF LOGDIR"""
import os, re, subprocess, sys, time
HERE = "ports/crashdump-mspm0"
sys.path.insert(0, HERE + "/host")
import crashdump_decode as cd
from run_faults import Console
elf, wrong, logs = sys.argv[1:4]
serial = os.environ["PROBE_SERIAL"]
EXPECT = {"1": "fault_null_call", "2": "fault_unaligned", "3": "fault_undefined", "4": "fault_recurse"}
marks = {}
for i, l in enumerate(open(HERE + "/board/main.c").read().splitlines(), 1):
    m = re.search(r"FAULT_LINE_(\d)", l)
    if m: marks[m.group(1)] = i
con = Console("/dev/cu.usbmodem%s1" % serial)
dec = HERE + "/host/crashdump_decode.py"
hits = named = wrongref = total = 0
for run in (1, 2, 3):
    log = open("%s/faults-run%d.txt" % (logs, run), "w")
    for f in "12345":
        total += 1
        con.buf = b""
        if not con.wait_for(rb"READY", 6): con.send("?")
        if not con.wait_for(rb"READY|STATE", 10):
            print("run %d fault %s: board silent; stopping" % (run, f)); log.write("silent\n"); return_code = 1; sys.exit(1)
        con.pump(1.2); con.buf = b""; con.send(f)
        got = con.wait_for(rb"CD1:[0-9a-f]+\r?\n", 90 if f == "4" else 8)
        if not got:
            print("run %d fault %s MISS no record; stopping" % (run, f)); log.write(con.buf.decode("latin1")); sys.exit(1)
        con.wait_for(rb"CYC \d+", 4); con.wait_for(rb"READY", 6)
        text = con.buf.decode("latin1")
        cyc = re.search(r"CYC (\d+)", text); rc = re.search(r"BOOT rc=(0x[0-9a-f]+)", text)
        tf = "%s/console-run%d-fault%s.txt" % (logs, run, f); open(tf, "w").write(text)
        d = cd.decode(text, elf)
        names = [(d[k] or {}).get("function") for k in ("pc", "lr")]
        lines = [(d[k] or {}).get("line") or "" for k in ("pc", "lr")]
        kind = d["record"]["kind"]; crc = d["record"]["crc_ok"]
        if f == "5":
            nm = "crashdump_soft_fault" in names; ln = True; ok = crc and kind == 3
        elif f == "4":
            nm = EXPECT[f] in names; ln = any(l.endswith("main.c:%d" % marks[f]) for l in lines); ok = crc and kind in (1, 2)
        else:
            nm = EXPECT[f] in names; ln = any(l.endswith("main.c:%d" % marks[f]) for l in lines); ok = crc and kind in (1, 2)
        ok_named = nm and ln
        # right ELF and wrong ELF, CLI outputs
        r = subprocess.run([sys.executable, "-I", dec, "--elf", elf, "--file", tf], capture_output=True, text=True)
        w = subprocess.run([sys.executable, "-I", dec, "--elf", wrong, "--file", tf], capture_output=True, text=True)
        open("%s/decode-right-run%d-fault%s.txt" % (logs, run, f), "w").write("exit %d\n%s%s" % (r.returncode, r.stdout, r.stderr))
        open("%s/decode-wrong-run%d-fault%s.txt" % (logs, run, f), "w").write("exit %d\n%s%s" % (w.returncode, w.stdout, w.stderr))
        refused = w.returncode == 3 and not re.search(r"fault_|main", w.stdout)
        hits += ok; named += ok_named; wrongref += refused
        msg = "run %d fault %s %s: kind=%s crc_ok=%s pc=%s lr=%s lines=%s flags=%s rc=%s cycles=%s named=%s right_exit=%d wrong_exit=%d refused=%s" % (
            run, f, "CAUGHT" if ok else "MISS", kind, crc, names[0], names[1], lines, ",".join(d["flags"]), rc.group(1) if rc else "?",
            cyc.group(1) if cyc else "?", ok_named, r.returncode, w.returncode, refused)
        print(msg); log.write(msg + "\n" + text + "\n--\n")
    log.close()
print("caught %d of %d; named %d of %d; wrong-ELF refused %d of %d" % (hits, total, named, total, wrongref, total))
