#!/usr/bin/env python3
"""Static scan of the layer's compiled objects for bodies that do not work on one chip.

A function counts as a stand-in when its code is only
  - `movs r0, #1; bx lr`   returns HAL_ERROR ("error"),
  - `bx lr`                does nothing ("noop"),
or when its code refers to a symbol `fr_absent_<X>` (a peripheral the chip does not have; written by gen_adapt.py) ("absent").
`movs r0, #0; bx lr` (returns HAL_OK and does nothing) is listed apart as "ok0"; it is not counted against a file because a
HAL_OK-only body is also what ST's own empty hooks look like. Weak definitions (the layer's overridable callbacks) are never
stand-ins: an empty weak callback is how ST's HAL ships them.

  scan(cc, objs, missing=()) ->  (missing: DriverLib names the chip's library does not define; touching one counts like touching an absent peripheral)
  {"error": [...], "noop": [...], "absent": [...], "ok0": [...], "defined": n}
Reads `tiarmobjdump -d -r`: one function per section (-ffunction-sections is the Arm Clang default).
"""
import re, subprocess

SEC = re.compile(r"^Disassembly of section \.text\.(\S+):")
LAB = re.compile(r"^[0-9a-f]+ <(\S+)>:")
INS = re.compile(r"^\s+[0-9a-f]+:\s+(?:(?:[0-9a-f]{2} )+\s*)?\t?(\S.*)$")
REL = re.compile(r"R_ARM_\w+\s+(\S+)")

def scan(cc, objs, missing=()):
    out = {"error": set(), "noop": set(), "absent": set(), "ok0": set(), "defined": 0}
    calls, tainted = {}, set()      # call graph inside the layer; a function that reaches an fr_absent_ reference is tainted
    for o in objs:
        weak = set()
        nm = subprocess.run([cc + "/bin/tiarmnm", "-g", "--defined-only", o], capture_output=True, text=True).stdout
        for line in nm.splitlines():
            p = line.split()
            if len(p) == 3 and p[1] in ("W", "w", "V", "v"): weak.add(p[2])
        dis = subprocess.run([cc + "/bin/tiarmobjdump", "-d", "-r", "--no-show-raw-insn", o], capture_output=True, text=True).stdout
        name, ins, absent = None, [], False
        cur = []
        def flush():
            if not name: return
            calls[name] = set(cur)
            if absent: tainted.add(name)
            if name in weak: return
            if not re.match(r"^(HAL_|LL_|BSP_|__HAL|__LL)", name): return
            out["defined"] += 1
            code = [re.sub(r"\s+", " ", i.split("@")[0]).strip() for i in ins]
            code = [c for c in code if c and c != "mov r8, r8" and not c.startswith(".word") and not c.startswith(".short")]
            if absent: out["absent"].add(name)
            elif code == ["bx lr"]:
                if not re.search(r"IRQHandler|Msp(De)?Init|Callback", name): out["noop"].add(name)   # ST's own hooks are empty on purpose
            elif code == ["movs r0, #0x1", "bx lr"]: out["error"].add(name)
            elif code == ["movs r0, #0x0", "bx lr"]: out["ok0"].add(name)
        for line in dis.splitlines():
            m = SEC.match(line)
            if m: flush(); name, ins, absent = re.sub(r"^fr_abs_", "", m.group(1)), [], False; cur = []; continue   # gen_absent.py puts each call in section .text.fr_abs_<name>
            if LAB.match(line): continue
            r = REL.search(line)
            if r:
                if r.group(1).startswith("fr_absent_") or r.group(1) in missing: absent = True      # a stand-in peripheral, or a DriverLib function this chip's library lacks
                else: cur.append(r.group(1))
                continue
            m = INS.match(line)
            if m: ins.append(m.group(1))
        flush()
    changed = True
    while changed:                       # taint travels up the call graph
        changed = False
        for f, cs in calls.items():
            if f not in tainted and cs & tainted: tainted.add(f); changed = True
    out["absent"] |= {f for f in tainted if re.match(r"^(HAL_|LL_|BSP_|__HAL|__LL)", f)}
    for k in ("error", "noop", "ok0"): out[k] -= out["absent"]
    return {k: sorted(v) if isinstance(v, set) else v for k, v in out.items()}

if __name__ == "__main__":
    import sys, json
    print(json.dumps(scan(sys.argv[1], sys.argv[2:]), indent=1))
