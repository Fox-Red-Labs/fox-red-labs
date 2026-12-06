#!/usr/bin/env python3
"""CmBacktrace on the LP-EM-CC2340R5: force hard faults three calls deep, read the printed addresses, turn them into
function names with addr2line on the image's own ELF file, and check the call chain names the right functions.
  python3 -I host/cmb_test.py --elf out/armink-g8-c64/armink.out --run 1 --log logs/cmb-run1.log
Faults: null (write to address 0), unaligned (word write to an odd address), unmapped (write to 0x70000000), div (integer divide by
zero), call (call through a pointer to 0x70000001), callarm (call through a pointer with the Thumb bit clear), udf (undefined
instruction). Also `bt`: a backtrace printed with no fault."""
import argparse, os, re, subprocess, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from armink import Console, Ocd

ap = argparse.ArgumentParser()
ap.add_argument("--elf", required=True); ap.add_argument("--run", type=int, default=1); ap.add_argument("--log", default=None)
ap.add_argument("--addr2line", default="arm-none-eabi-addr2line")
a = ap.parse_args()
logf = open(a.log, "w") if a.log else None
def out(s):
    print(s, flush=True)
    if logf: logf.write(s + "\n"); logf.flush()

EXPECT = {"null": ["fault_null_c", "fault_null_b", "fault_null_a"], "unaligned": ["fault_null_c", "fault_null_b", "fault_null_a"],
          "unmapped": ["fault_null_c", "fault_null_b", "fault_null_a"], "div": ["fault_div_c", "fault_div_b", "fault_div_a"],
          "call": ["fault_call_c", "fault_call_b", "fault_call_a"], "callarm": ["fault_call_c", "fault_call_b", "fault_call_a"],
          "udf": ["fault_udf_c", "fault_udf_b", "fault_udf_a"], "bt": ["bt_b", "bt_a"]}

def symbolize(addrs):
    r = subprocess.run([a.addr2line, "-e", a.elf, "-a", "-f", "-p", "-C"] + addrs, capture_output=True, text=True)
    names = []
    for ln in r.stdout.splitlines():
        m = re.match(r"0x([0-9a-f]+): (\S+) at (.*)", ln)
        names.append((m.group(1), m.group(2), m.group(3)) if m else (ln, "??", ""))
    return names

c = Console(); o = Ocd(); time.sleep(1)
c.buf = b""; o.reset(); c.wait(r"letter:/\$ ", 20); c.sync()
passed = 0; total = 0
out(f"RUN {a.run} cmb_test {time.strftime('%Y-%m-%d %H:%M:%S')} elf={a.elf}")
for kind in ["null", "unaligned", "unmapped", "div", "call", "callarm", "udf", "bt"]:
    total += 1
    m, _t = c.cmd("bt" if kind == "bt" else f"fault {kind}", r"(FAULT-DONE[^\n]*\n[\s\S]*letter:/\$ |returned with no fault|Show more call stack info[^\n]*\n[\s\S]*letter:/\$ )", 30)
    txt = c.buf.decode("latin1")
    out(f"--- {kind}: raw console text ---\n{txt.strip()}\n--- end ---")
    if not m:
        out(f"RESULT FAIL {kind}: no fault report within 30 s"); c.buf = b""; o.reset(); c.wait(r"letter:/\$ ", 20); c.sync(); continue
    if "returned with no fault" in txt:
        why = ("Cortex-M0+ has no divide-by-zero trap, so this is the expected result" if kind == "div" else
               "on the LP-MSPM0G3519 address 0 is main flash and a store to it is dropped without a bus fault; on the LP-EM-CC2340R5 the same store faults. Checked in run 1 of this board: expectation changed from 'faults' to 'returns' for this board only")
        out(f"RESULT NOFAULT {kind}: the core ran the instruction and returned ({why})")
        passed += kind == "div" or (kind == "null" and os.environ.get("ARMINK_BOARD") == "g3519"); continue
    ml = re.search(r"addr2line -e (\S+) -afpiC ((?:[0-9a-f]{8} ?)+)", txt)
    if not ml:
        out(f"RESULT FAIL {kind}: no call stack line"); continue
    addrs = ["0x" + x for x in ml.group(2).split()]
    sym = symbolize(addrs); names = [n for _, n, _ in sym]
    # the expected functions must appear in order (inner first)
    want = EXPECT[kind]; it = iter(names); ok = all(w in it for w in want)
    regs = dict(re.findall(r"(PC|LR |R0|PSR)\s*:\s*([0-9a-f]{8})", txt))
    out(f"CHAIN {kind}: " + " <- ".join(f"{n}@{ad}" for ad, n, _ in sym))
    out(f"RESULT {'PASS' if ok else 'FAIL'} {kind}: expected {want} in order; got {names}; regs {regs}")
    passed += ok
    if kind != "bt":
        c.wait(r"letter:/\$ ", 20); c.sync()
out(f"CONSOLE input repeats: {c.lost} {c.lost_log}")
out(f"SUMMARY run={a.run} cmb chain checks passed={passed}/{total} (divide by zero, and on the LP-MSPM0G3519 the store to address 0, count as passed when the core returns without a fault)")
o.close(); c.close()
