#!/usr/bin/env python3
"""Writes adapt/<target>/fr_adapt.h: stand-ins for the peripherals and names the layer uses and the chip's header lacks,
so the layer's code can be COMPILED for that chip and the ST corpus measured against it.

  python3 gen_adapt.py <target> [--max-rounds 8]

How: compile the layer's header and its four sources with the chip's flags, read every "use of undeclared identifier",
and define it:
  - a peripheral instance the chip lacks (GPIOB, TIMG6, SPI1 ...): `((__typeof__(*<sibling>)*)fr_absent_<NAME>)`, a pointer to an
    undefined data symbol, with the chip's own instance of the same kind as the type. Any function that touches it keeps an
    undefined `fr_absent_*` reference, which stubscan.py reads: such a function is NOT counted as working.
  - an interrupt name (`*_IRQn`): -20, the layer's FR_IRQ_NONE value.  A pin-mux word or DMA trigger: 0.  A base address: 0.
Nothing here makes the chip do anything; it makes the compile reach the next real problem. What stays unresolved is
written to adapt/<target>/UNRESOLVED.txt (that is the list of layer changes the chip needs).
"""
import argparse, glob, json, os, re, subprocess, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import run_coverage as rc

INST = re.compile(r"^(GPIO[A-Z]|TIM[AGB]\d+(_\d)?|UART\d+|SPI\d+|I2C\d+|ADC\d+|WWDT\d+|DAC\d*|COMP\d+|OPA\d+|RTC\w*|DMA|CRC\w*|VREF|MCAN\d+|TRNG|AES\w*|UC\d+\w*|USB\w*|IWDT\d*)$")

def kind_of(x):
    m = re.match(r"^([A-Z]+)", x)
    c = m.group(1)
    return "GPIO" if c.startswith("GPIO") else c

def main():
    ap = argparse.ArgumentParser(); ap.add_argument("target"); ap.add_argument("--max-rounds", type=int, default=8)
    a = ap.parse_args()
    t = rc.JT[a.target]
    sdk, cc = rc.tool_path(t["sdk"]), rc.tool_path("ticlang")
    ad = os.path.join(HERE, "adapt", a.target); os.makedirs(ad, exist_ok=True)
    has = sorted({i for v in t["peripherals"].values() for i in v})
    cls = {}
    for i in has: cls.setdefault(kind_of(i), i)
    for k in ("TIMA", "TIMG", "TIMB"):                       # a timer kind the chip lacks borrows another timer's type
        if k not in cls: cls[k] = next((cls[o] for o in ("TIMG", "TIMA", "TIMB") if o in cls), None) or cls.get(k)
        if cls.get(k) is None: del cls[k]
    if "GPIO" in cls: cls["GPIO"] = "GPIOA" if "GPIOA" in has else cls["GPIO"]
    defs, fields = {}, {}
    # M33 and other cores whose DriverLib keeps dl_core.h in another folder: a one-line forwarder (never an edit of the layer)
    sh = t.get("core_header_shim")
    if sh:
        p = os.path.join(ad, "inc", sh["from"]); os.makedirs(os.path.dirname(p), exist_ok=True)
        open(p, "w").write("/* the layer includes the M0+ path; this chip's DriverLib keeps the same header here */\n#include <%s>\n" % sh["to"])
    core_inc = sdk + "/source/third_party/CMSIS/Core/Include"
    incs = ([os.path.join(ad, "inc")] if sh else []) + [os.path.join(rc.LAYER, "include"), rc.LAYER, core_inc, sdk + "/source"]
    flags = [*t["arch"], "-O2", "-w", "-ferror-limit=0", "-D" + t["device_define"], *["-D" + d for d in t.get("extra_defs", []) + t.get("layer_defs", [])]]
    probe = os.path.join(tempfile.mkdtemp(), "probe.c"); open(probe, "w").write("int fr_probe;\n")
    unresolved, first_round = {}, {}
    # as shipped: the layer's sources with no stand-in at all
    empty = os.path.join(tempfile.mkdtemp(), "empty.h"); open(empty, "w").write("#include <stdint.h>\n")
    as_shipped = {}
    for s_ in [probe] + sorted(glob.glob(os.path.join(rc.LAYER, "stm32_*.c"))):
        r_ = subprocess.run([cc + "/bin/tiarmclang", *flags, "-include", empty, "-include", os.path.join(rc.LAYER, "stm32_hal_mspm0.h"), "-c", s_, "-o", os.devnull, *["-I" + i for i in incs]], capture_output=True, text=True)
        as_shipped[os.path.basename(s_)] = sum(1 for l in r_.stderr.splitlines() if ": error:" in l or "fatal error" in l)
    # round 0: names the layer's headers and sources mention that expand later in ST code (TIM3 -> TIMG7_BASE): find the ones the chip's header lacks with the preprocessor
    toks = set()
    for f in glob.glob(os.path.join(rc.LAYER, "stm32_*.[ch]")) + glob.glob(os.path.join(rc.LAYER, "stm32_*.inc")):
        toks |= set(re.findall(r"\b((?:GPIO[A-Z]|TIM[AGB]\d+(?:_\d)?|UART\d+|SPI\d+|I2C\d+|ADC\d+|WWDT\d+|COMP\d+|OPA\d+|DAC\d*|MCAN\d+|UC\d+)(?:_BASE|_INT_IRQn)?|[A-Z0-9]+_INT_IRQn|IOMUX_PINCM\d+|DMA_[A-Z0-9_]+_TRIG)\b", open(f, errors="replace").read()))
    pre = os.path.join(tempfile.mkdtemp(), "p0.c")
    open(pre, "w").write('#include "stm32_hal_mspm0.h"\n' + "".join("long fr_t%d = (long)(%s);\n" % (n, x) for n, x in enumerate(sorted(toks))))
    r0 = subprocess.run([cc + "/bin/tiarmclang", *flags, "-fsyntax-only", pre, *["-I" + i for i in incs]], capture_output=True, text=True)
    absent0 = set(re.findall(r"undeclared identifier '(\w+)'", r0.stderr))
    for x in sorted(absent0):
        if x in defs: continue
        if x.endswith("_IRQn"): defs[x] = "#define %s (-20)" % x
        elif x.endswith("_BASE"): defs[x] = "extern char fr_absent_%s[256];\n#define %s ((uint32_t)(uintptr_t)fr_absent_%s)" % (x, x, x)     # an address of a block the chip lacks: an undefined data symbol, so a file that uses it shows in the link scan
        elif x.startswith("IOMUX_PINCM") or x.endswith("_TRIG"): defs[x] = "#define %s 0u" % x
        elif INST.match(x) and kind_of(x) in cls: defs[x] = "extern char fr_absent_%s[256];\n#define %s ((__typeof__(*%s)*)(void *)fr_absent_%s)" % (x, x, cls[kind_of(x)], x)
    for rnd in range(a.max_rounds):
        body = ["/* generated by gen_adapt.py for %s: stand-ins so the layer compiles; see that script */" % a.target, "#ifndef FR_ADAPT_H", "#define FR_ADAPT_H", "#include <stdint.h>"]
        for n in sorted(defs): body.append(defs[n])
        body.append("#endif")
        h = os.path.join(ad, "fr_adapt.h"); open(h, "w").write("\n".join(body) + "\n")
        srcs = [probe] + sorted(glob.glob(os.path.join(rc.LAYER, "stm32_*.c")))
        new, unresolved, nerr = 0, {}, {}
        for s in srcs:
            r = subprocess.run([cc + "/bin/tiarmclang", *flags, "-include", h, "-include", os.path.join(rc.LAYER, "stm32_hal_mspm0.h"), "-c", s, "-o", os.devnull, *["-I" + i for i in incs]], capture_output=True, text=True)
            nerr[os.path.basename(s)] = sum(1 for l in r.stderr.splitlines() if ": error:" in l or "fatal error" in l)
            for line in r.stderr.splitlines():
                mt = re.search(r"error: unknown type name '([A-Za-z0-9_]+)'", line)
                md = re.search(r"error: field designator '(\w+)' does not refer to any field in type '(?:const )?(\w+)'", line)
                if md and md.group(2) in defs and md.group(2) in fields:
                    if md.group(1) not in fields[md.group(2)]: fields[md.group(2)].append(md.group(1)); defs[md.group(2)] = "typedef struct { int fr_absent; %s } %s;" % (" ".join("uint32_t %s;" % f for f in fields[md.group(2)]), md.group(2)); new += 1
                    continue
                mf = re.search(r"error: call to undeclared function '([A-Za-z0-9_]+)'", line)
                if mt and re.match(r"^(DL_\w+|\w+_Regs)$", mt.group(1)) and mt.group(1) not in defs:
                    defs[mt.group(1)] = "typedef struct { int fr_absent; } %s;" % mt.group(1); fields[mt.group(1)] = []; new += 1; continue
                if mf and mf.group(1).startswith("DL_") and mf.group(1) not in defs:      # a DriverLib function this chip's library lacks: declared so the compile goes on; the link check reports it
                    defs[mf.group(1)] = "int %s();" % mf.group(1); new += 1; continue
                m = re.search(r"error: use of undeclared identifier '([A-Za-z0-9_]+)'", line)
                if m and m.group(1).endswith("_IDX") and m.group(1) not in defs:      # an enum used as a cast
                    defs[m.group(1)] = "typedef int %s;" % m.group(1); new += 1; continue
                if m and re.match(r"^(DL_[A-Z0-9_]+|[A-Z0-9]+_[A-Z0-9_]*_(OFS|MASK|ACTIVE|INACTIVE|ENABLE|DISABLE))$", m.group(1)) and m.group(1) not in defs and m.group(1).upper() == m.group(1):
                    defs[m.group(1)] = "#define %s %du" % (m.group(1), 0x7000 + len(defs)); new += 1; continue
                if not m:
                    if ": error:" in line or "fatal error" in line: unresolved.setdefault(line.split(": ", 1)[-1][:150], os.path.basename(s))
                    continue
                x = m.group(1)
                if x in defs: continue
                if x.endswith("_IRQn"): d = "#define %s (-20)" % x
                elif x.endswith("_BASE"): d = "extern char fr_absent_%s[256];\n#define %s ((uint32_t)(uintptr_t)fr_absent_%s)" % (x, x, x)
                elif x.startswith("IOMUX_PINCM") or x.endswith("_TRIG"): d = "#define %s 0u" % x
                elif INST.match(x) and kind_of(x) in cls:
                    d = "extern char fr_absent_%s[256];\n#define %s ((__typeof__(*%s)*)(void *)fr_absent_%s)" % (x, x, cls[kind_of(x)], x)
                else:
                    unresolved.setdefault("undeclared identifier '%s'" % x, os.path.basename(s)); continue
                defs[x] = d; new += 1
        if rnd == 0: first_round = nerr
        print("round", rnd + 1, "new", new, "unresolved", len(unresolved))
        if not new: break
    json.dump({"errors_as_shipped": as_shipped, "errors_before_stand_ins": first_round, "stand_ins": len(defs)}, open(os.path.join(ad, "as_is.json"), "w"), indent=1)
    if not defs and os.path.exists(os.path.join(ad, "fr_adapt.h")): os.unlink(os.path.join(ad, "fr_adapt.h"))      # nothing to stand in for: the chip builds the layer as it is
    open(os.path.join(ad, "UNRESOLVED.txt"), "w").write("".join("%s   [%s]\n" % (k, v) for k, v in sorted(unresolved.items())))
    print(a.target, len(defs), "stand-ins;", len(unresolved), "unresolved ->", os.path.join(ad, "UNRESOLVED.txt"))

if __name__ == "__main__":
    main()
