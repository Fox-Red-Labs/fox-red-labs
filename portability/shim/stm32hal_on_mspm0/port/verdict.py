#!/usr/bin/env python3
"""verdict.py: the block at the top of PORT-REPORT.md, and the register-touch section. Pure functions over what frl_port.py already has; no tool runs here.

verdict(ctx) -> {"lines": [...markdown...], "json": {...}}
  ctx keys: board, chk (list of check results or None), calls, touches (regscan rows or None), pins, clock, sizes, stop, run, chip ({flash_kb, ram_kb} of the TI board or {})
touch_section(touches) -> markdown lines
"""
import collections, re


# The header that declares a standard C name, for the names ST's toolchain lets a file use without the include (its libstdc++ and newlib headers pull the declaration in) and TI's library does not.
LIBC_HEADERS = {**{n: "stdlib.h" for n in ("malloc", "calloc", "realloc", "free", "abs", "labs", "atoi", "atol", "atof", "strtol", "strtoul", "strtod", "qsort", "bsearch", "rand", "srand", "exit", "abort")},
                **{n: "string.h" for n in ("memcpy", "memmove", "memset", "memcmp", "memchr", "strlen", "strcpy", "strncpy", "strcat", "strncat", "strcmp", "strncmp", "strchr", "strrchr", "strstr")},
                **{n: "stdio.h" for n in ("printf", "sprintf", "snprintf", "puts", "putchar", "sscanf")}}
INT_NULL = re.compile(r"incompatible pointer to integer conversion (?:passing|assigning|initializing|returning|sending)[^\n]*'void \*'")
REG_MEMBER = re.compile(r"no member named '\w+' in '(?:struct )?(\w*_TypeDef|\w+_Regs|fr_\w+|FR_\w+)'")
REG_MACRO = re.compile(r"use of undeclared identifier '(TIM_(?:SR|CR1|CR2|DIER|EGR|CCER|CCMR\d|BDTR|SMCR|PSC|ARR|CNT|RCR|CCR\d)_\w+|FLASH_(?:SR|CR|ACR|KEYR|OPTR)_\w+|SPI_(?:CR1|CR2|SR|DR)_\w+|DMA_(?:CCR|CNDTR|CMAR|CPAR|ISR|IFCR)_\w+|"
                       r"I2C_(?:CR1|CR2|ISR|ICR|TIMINGR)_\w+|USART_(?:CR1|CR2|CR3|BRR|SR|ISR|ICR)_\w+|LPTIM_(?:CR|IER|ICR|ISR|ARR|CNT|CMP)_\w+|RCC_\w+ENR_\w+|GPIO_CR[LH]_\w+|CAN_(?:MCR|MSR|IER|BTR|FMR|RF0R|TSR|TDT0R|RI0R|RDT0R)_\w+|EXTI_\w+|FR_NO_EQUIVALENT\w*)'")


def cause(msg):
    """What kind of change one compiler message asks for: null (a NULL where an integer goes), register (a direct register access or one of its bit macros), header (an include that neither the project nor the layer provides), \
    collision (the project's own declaration against the layer's), libc (a C library name with no header), name (a call, type or constant the layer does not define), other."""
    if INT_NULL.search(msg): return "null"
    if REG_MEMBER.search(msg) or "is unavailable: no equivalent register" in msg or REG_MACRO.search(msg): return "register"
    if "file not found" in msg: return "header"
    if re.search(r"conflicting types for|redefinition of|too few arguments to function call|too many arguments to function call", msg): return "collision"
    m = re.search(r"use of undeclared identifier '(\w+)'|implicit declaration of function '(\w+)'", msg)
    if m and (m.group(1) or m.group(2)) in LIBC_HEADERS: return "libc"
    if m or "unknown type name" in msg: return "name"
    return "other"


CAUSE_TEXT = {
    "register": "are direct register accesses with no counterpart on this chip (each needs a HAL or LL call in its place, or has none: REGISTERS.md)",
    "name": "use a call, type or constant the layer does not define (a name to add to the layer, or to replace in the project)",
    "header": "include a header that neither the project nor the layer provides (it comes from a library the repository does not carry)",
    "libc": "use a C library name without its header (ST's toolchain accepts it because its own headers include it; add the include)",
    "collision": "declare a name that conflicts with a declaration of the layer or of TI's library",
    "other": "have another cause (see the message)",
}
OWN_BUG_TEXT = "NULL passed where an integer goes, which the ST compiler rejects too"


def _n(x):
    return f"{x:,}"


def _calls(calls):
    k = collections.Counter(r["class"] for r in calls)
    unchecked = [r for r in calls if r["class"] == "carried" and not r["ran_on_a_board"]]
    return {"carried": k["carried"], "stand_in": k["stand-in"], "missing": k["missing"], "unknown": k["unknown"], "carried_never_run": len(unchecked),
            "stand_in_names": [r["call"] for r in calls if r["class"] == "stand-in" and not r.get("harmless")], "stand_in_harmless": len([r for r in calls if r["class"] == "stand-in" and r.get("harmless")]), "missing_names": [r["call"] for r in calls if r["class"] == "missing"]}


def _instances(pins):
    """ST instances that will not work as written: (kind, [names], reason)."""
    out = []
    for s in (pins or {}).get("shared", []):
        if s["kind"] == "timer" and not s.get("unrouted"): continue
        out.append({"kind": s["kind"], "instances": s["instances"], "why": ("got no chip timer on this board" if s["kind"] == "timer" else "got no pins on this board") if s.get("unrouted") else "share one block on this board"})
    return out


TITLE = {"FREERTOS": "FreeRTOS", "USB_DEVICE": "USB device", "USB_HOST": "USB host", "FATFS": "FatFs", "LWIP": "LwIP", "USBPD": "USB Power Delivery"}


def lines_note(J):
    """' (N compiler messages)' when the messages are not the lines, and the lines held by middleware that is not in the repository."""
    t = ""
    if J.get("lines_to_change") is not None and J.get("messages") not in (None, J["lines_to_change"]): t += f" ({J['messages']} compiler messages)"
    if J.get("held_lines"): t += f"; {J['held_lines']} more header lines are held by " + " and ".join(TITLE.get(m, m) for m in J["held_by"]) + " (sources not in this repository)"
    if J.get("own_bug_lines"): t += f"; {J['own_bug_lines']} more {'line is' if J['own_bug_lines'] == 1 else 'lines are'} the project's own bug (its code does not compile on the ST side either)"
    return t


def verdict(ctx):
    chk, calls, touches, pins, clock, sizes, stop, run = (ctx.get(k) for k in ("chk", "calls", "touches", "pins", "clock", "sizes", "stop", "run"))
    calls = calls or []
    sizes = sizes or {}
    chip = ctx.get("chip") or {}
    J = {}
    # files and lines
    if chk is not None:
        bad = [c for c in chk if c["errors"]]
        J["files_ok"], J["files_total"] = len(chk) - len(bad), len(chk)
        be = ctx.get("build_errors") or []
        mine = lambda e: not e.get("held") and not e.get("own_bug")                          # a line to change for the port: not held by middleware, not the project's own bug
        J["lines_to_change"] = len({(e["abs"], e["line"]) for c in chk for e in c["errors"] if mine(e)} | {(e["abs"], e["line"]) for e in be})
        J["messages"] = sum(1 for c in chk for e in c["errors"] if not e.get("repeat") and mine(e)) + len(be)
        held = {(e["abs"], e["line"]) for c in chk for e in c["errors"] if e.get("held")}
        J["held_lines"] = len(held)
        J["held_by"] = sorted({e["held"] for c in chk for e in c["errors"] if e.get("held")})
        J["lines_from_build"] = len({(e["abs"], e["line"]) for e in be})
        own = {(e["abs"], e["line"]) for c in chk for e in c["errors"] if e.get("own_bug") and not e.get("held")}
        J["own_bug_lines"] = len(own)
        by = {}
        for e in [x for c in chk for x in c["errors"] if mine(x)] + list(be): by.setdefault((e["abs"], e["line"]), cause(e["msg"]))
        J["lines_by_cause"] = dict(collections.Counter(by.values()))
        files = f"{J['files_ok']} of {J['files_total']}"
    else:
        files = "not checked (stopped before the compile)"; J["files_ok"] = J["files_total"] = None; J["lines_to_change"] = None; J["own_bug_lines"] = 0; J["lines_by_cause"] = {}
    c = _calls(calls); J["calls"] = c
    # register touches
    if touches is None:
        tl = "not scanned"; J["register_touches"] = None
    else:
        k = collections.Counter(t["class"] for t in touches)
        harmless = sum(1 for t in touches if t["class"] == "does-nothing" and t["harmless"])
        J["register_touches"] = {"total": len(touches), "carried": k["carried"], "does_nothing": k["does-nothing"], "does_nothing_harmless": harmless, "no_compile": k["no-compile"], "unchecked": k["unchecked"], "raw_address": k["raw-address"]}
        tl = f"{len(touches)}: {k['carried']} carried, {k['does-nothing']} compile but do nothing" + (f" ({harmless} of them harmless: clock enables and settings this chip does not have)" if harmless else "") + f", {k['no-compile']} do not compile" + (f", {k['unchecked']} unchecked" if k["unchecked"] else "") + (f", {k['raw-address']} write a raw address (unsafe, not verified)" if k["raw-address"] else "")
    # instances and pins
    inst = _instances(pins); J["instances_not_placed"] = inst
    unm = (pins or {}).get("unmapped", []); J["pins_not_mapped"] = len(unm)
    il = "none" if not inst else "; ".join(f"{' and '.join(i['instances'])} ({i['why']})" for i in inst)
    # clock
    if clock and clock.get("cpu_hz"):
        J["clock"] = {"asked_hz": clock["requested_hz"], "given_hz": clock["cpu_hz"]}
        cl = f"asked {clock['requested_hz'] / 1e6:g} MHz, given {clock['cpu_hz'] / 1e6:g} MHz" + ("" if clock["cpu_hz"] == clock["requested_hz"] else f" (cycle-counting code runs {clock['requested_hz'] / clock['cpu_hz']:.2f} times slower)")
    else:
        J["clock"] = None; cl = (clock or {}).get("note", "not planned")
    # size
    ti, st = sizes.get("ti"), sizes.get("st", {})
    J["size"] = {"ti": ti and {"flash": ti["flash"], "ram": ti["ram"]}, "st": ({"flash": st["flash"], "ram": st["ram"]} if st.get("flash") else None), "chip_flash_kb": chip.get("flash_kb"), "chip_ram_kb": chip.get("ram_kb")}
    if ti:
        fl = f"TI {_n(ti['flash'])} bytes" + (f" of {chip['flash_kb']:g} kB" if chip.get("flash_kb") else "") + (f", ST build {_n(st['flash'])}" if st.get("flash") else ", no ST build to compare")
        rm = f"TI {_n(ti['ram'])} bytes" + (f" of {chip['ram_kb']:g} kB" if chip.get("ram_kb") else "") + (f", ST build {_n(st['ram'])}" if st.get("ram") else "")
    else:
        fl = rm = "no image" + (f" (ST build: {_n(st['flash'])} bytes flash, {_n(st['ram'])} RAM" + (f"; the chip has {chip['flash_kb']:g} kB flash, {chip['ram_kb']:g} kB RAM" if chip.get("flash_kb") and chip.get("ram_kb") else "") + ")" if st.get("flash") else "")
    L = ["## Verdict", "",
         f"- Files that compile unchanged: {files}",
         f"- Lines a person must change: {J['lines_to_change'] if J['lines_to_change'] is not None else 'not checked'}" + lines_note(J),
         f"- Calls: {c['carried']} carried, {c['stand_in']} stand-in, {c['missing']} missing" + (f", {c['unknown']} not classified" if c["unknown"] else "") + f"; {c['carried_never_run']} of the carried calls no board run has ever checked",
         f"- Direct register touches: {tl}",
         f"- ST instances not placed: {il}" + (f"; {len(unm)} pins not mapped" if unm else ""),
         f"- Clock: {cl}",
         f"- Flash: {fl}",
         f"- RAM: {rm}", ""]
    # what is left, most blocking first
    left = []
    if stop: left.append(f"The run stopped at \"{stop.step}\": {str(stop).splitlines()[0][:200]}")
    if J["lines_to_change"]:
        nf = len({e["abs"] for c in (chk or []) for e in c["errors"] if not e.get("held") and not e.get("own_bug")} | {e["abs"] for e in (ctx.get("build_errors") or [])})
        by = J.get("lines_by_cause") or {}
        parts = [f"{by[k]} {CAUSE_TEXT[k]}" for k in ("register", "name", "header", "libc", "collision", "other") if by.get(k)]
        if by.get("null"): parts.append(f"{by['null']} pass NULL where an integer goes (the ST compiler was not asked, or accepts it)")
        left.append(f"{J['lines_to_change']} {'line' if J['lines_to_change'] == 1 else 'lines'} in {nf} {'file' if nf == 1 else 'files'} do not compile against the layer (table under Lines to change)"
                    + (f" ({J['lines_from_build']} of them found only by the build step)" if J.get("lines_from_build") else "") + (": " + "; ".join(parts) if parts else "") + ".")
    if J.get("own_bug_lines"):
        left.append(f"{J['own_bug_lines']} {'line is' if J['own_bug_lines'] == 1 else 'lines are'} the project's own bug: {OWN_BUG_TEXT}. Not counted as lines to change for the port; the report lists them apart, with a suggested fix.")
    if J.get("held_lines"):
        left.append(f"{J['held_lines']} header lines are held by " + " and ".join(TITLE.get(m, m) for m in J["held_by"]) + ": the project includes their headers and the repository carries no sources for them (CubeMX regenerates them where it enabled them); they are not lines to change here.")
    if c["missing"]: left.append(f"{c['missing']} calls the layer does not have: " + ", ".join(f"`{n}`" for n in c["missing_names"][:8]) + (" ..." if len(c["missing_names"]) > 8 else "") + ".")
    if inst: left.append("ST instances that will not work as written: " + "; ".join(f"{' and '.join(i['instances'])} ({i['why']})" for i in inst) + ". Give each its own block, or merge the project's use of them.")
    if touches:
        nd = [t for t in touches if t["class"] == "does-nothing" and not t["harmless"]]
        nc = [t for t in touches if t["class"] == "no-compile"]
        if nd: left.append(f"{len(nd)} register {'touch compiles' if len(nd) == 1 else 'touches compile'} and {'does' if len(nd) == 1 else 'do'} nothing (the dangerous case; first at `{nd[0]['file']}:{nd[0]['line']}`): the program runs and the register write or flag test has no effect.")
        if nc and not J["lines_to_change"]: left.append(f"{len(nc)} register touches stop the compiler where the compiler looked (see Register touches).")
        elif nc: left.append(f"{len(nc)} register touches are among the lines that do not compile (see Register touches for the HAL call to use).")
        ra = [t for t in touches if t["class"] == "raw-address"]
        if ra: left.append(f"{len(ra)} register {'touch writes' if len(ra) == 1 else 'touches write'} a raw ST address (first at `{ra[0]['file']}:{ra[0]['line']}`): unsafe and not verified on this chip, where that address is something else.")
        un = [t for t in touches if t["class"] == "unchecked"]
        if un: left.append(f"{len(un)} register touches compile and the layer headers say nothing about them: read them (see Register touches).")
    if c["stand_in_names"]: left.append(f"{len(c['stand_in_names'])} {'call' if len(c['stand_in_names']) == 1 else 'calls'} the layer accepts and does nothing with, or answers with an error: " + ", ".join(f"`{n}`" for n in c["stand_in_names"][:8]) + (" ..." if len(c["stand_in_names"]) > 8 else "") + ". The Stand-in table says what each one costs; decide whether the program needs it."
                                        + (f" {c['stand_in_harmless']} more left out: clock enables and settings this chip does not have." if c["stand_in_harmless"] else ""))
    if unm: left.append(f"{len(unm)} ST pins have no TI pin (table under Pins): " + ", ".join(sorted({u['st_signal'] for u in unm})[:6]) + (" ..." if len({u['st_signal'] for u in unm}) > 6 else "") + ".")
    if (pins or {}).get("clashes"): left.append("Moved GPIO pins that land on pins the layer uses for another feature (see Pins).")
    if clock and clock.get("cpu_hz") and clock["cpu_hz"] != clock["requested_hz"]: left.append(f"Clock {clock['cpu_hz'] / 1e6:g} MHz against {clock['requested_hz'] / 1e6:g} MHz asked: check code that counts CPU cycles.")
    if st.get("flash") and chip.get("flash_kb") and not ti and st["flash"] > chip["flash_kb"] * 1024: left.append(f"The ST build is {_n(st['flash'])} bytes of flash and the chip has {chip['flash_kb']:g} kB: it will not fit as built.")
    if c["carried_never_run"]: left.append(f"{c['carried_never_run']} carried calls have a body in the layer that no board run has checked: the first run on a board is where they are tested.")
    left.append("Nothing here says the program behaves: only a run on a board does." if not run else "The board run above is what was observed; a run with the real parts attached has not been done.")
    J["left"] = left
    L += ["### What is left for a person", ""] + [f"{i}. {x}" for i, x in enumerate(left, 1)] + [""]
    return {"lines": L, "json": J}


def _group(touches):
    g = collections.OrderedDict()
    for t in touches: g.setdefault((t["expr"], t["why"], t["class"]), []).append(t)
    return g


def touch_section(touches):
    if touches is None: return ["## Register touches", "", "Not scanned.", ""]
    label = {"carried": "carried", "does-nothing": "compiles but does nothing", "no-compile": "does not compile", "unchecked": "compiles, unchecked", "raw-address": "unsafe, not verified: raw address"}
    L = ["## Register touches", "",
         "Every place the project's own files touch an ST register directly: `x->REG`, `hspi.Instance->REG`, `READ_REG`, `WRITE_REG`, `MODIFY_REG`, `SET_BIT`, `CLEAR_BIT`, a `__HAL_*` macro that writes a register, a flag the chip cannot report, a raw ST address. "
         "Struct fields of a HAL handle (`hspi.Init.Mode`) are not touches. Carried: the layer acts on it (REGISTERS.md in the layer folder). "
         "Compiles but does nothing: the program builds and the access has no effect (the dangerous case). Does not compile: the compiler stops on it, or REGISTERS.md says it does. Raw address: the line stores to a literal ST address; on this chip that address is something else, so the store is unsafe and not verified.", ""]
    if not touches: return L + ["None found.", ""]
    k = collections.Counter(t["class"] for t in touches)
    L += [f"{len(touches)} touches: {k['no-compile']} do not compile, {k['does-nothing']} compile but do nothing, {k['unchecked']} unchecked, {k['raw-address']} write a raw address, {k['carried']} carried.", ""]
    single = [t for t in touches if t["class"] in ("no-compile", "does-nothing", "unchecked", "raw-address") and not t["harmless"]]
    if single:
        L += ["| File and line | Touch | Class | What the layer does | Evidence |", "|---|---|---|---|---|"]
        for t in single[:80]:
            sn = t["text"].replace("|", "\\|").replace("`", "'")
            L.append(f"| `{t['file']}:{t['line']}`<br>`{sn}` | {t['access']} `{t['expr']}`" + (f" via `{t['via']}`" if t["via"] else "") + f" | {label[t['class']]} | {t['why']} | {t['evidence']} |")
        if len(single) > 80: L.append(f"| {len(single) - 80} more | | | | all in port-report.json |")
        L.append("")
    rest = [t for t in touches if t not in single]
    if rest:
        L += ["Carried, and the harmless ones, grouped by what is touched (every place is in port-report.json):", "", "| Touch | Class | Places | What the layer does |", "|---|---|---|---|"]
        for (expr, why, cls), ts in _group(rest).items():
            where = ", ".join(f"`{t['file']}:{t['line']}`" for t in ts[:6]) + (f" and {len(ts) - 6} more" if len(ts) > 6 else "")
            L.append(f"| `{expr}` ({ts[0]['access']}) | {label[cls]}{' (harmless)' if ts[0]['harmless'] else ''} | {len(ts)}: {where} | {why} |")
        L.append("")
    return L
