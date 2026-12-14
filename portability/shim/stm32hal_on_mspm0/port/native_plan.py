#!/usr/bin/env python3
"""native_plan.py: a plan for moving a ported STM32 project off the layer, one source file at a time.

  python3 port/native_plan.py <st-project-folder> --to <board> --out <dir> [--ioc FILE]

For each of the project's own source files: the HAL, LL and BSP calls it makes and, for each call, the TI DriverLib (DL_*) and CMSIS calls the layer's own
body makes for it, found by reading the layer sources (the branches that are active on that board, the called function one level down, and the called
helpers one level further). A call whose body or macro the tool cannot find, or whose body makes no DL_ call, is marked "none found". Also: the TI block
each ST instance the file uses maps to (the pin step's st_pinmap.h routes when the project has a CubeMX file, else the layer's fixed instance map), the
interrupt vectors and services the layer keeps while it is linked, and an order to convert the files in (the files that call no other file of the
project first, then the fewest distinct calls).

Writes <out>/NATIVE-PLAN.md and <out>/native-plan.json. Nothing in the project folder is edited or copied. Read the plan with NATIVE.md (the mixing rules).
Imports frl_port.py (intake, call scan, pin step); does not change it. Host only: no compiler, no board.
"""
import argparse, json, os, re, sys

HERE = os.path.dirname(os.path.abspath(__file__))
LAYER = os.path.dirname(HERE)
sys.path.insert(0, HERE)
import frl_port  # noqa: E402  (also puts cubemx/ and coverage/ on sys.path)

# ----------------------------------------------------------------------------------------------- the layer sources, read as the board builds them
BOARD_DEFS = {
    "mspm0g3507": {"__MSPM0G3507__"},
    "mspm0g3519": {"__MSPM0G3519__"},
    "mspm0g5187": {"__MSPM0G5187__"},
    "mspm0l2228": {"__MSPM0L2228__"},
    "mspm0l1306": {"__MSPM0L1306__", "FR_SMALL", "FR_BOARD_L1306"},
    "mspm0c1104": {"__MSPM0C1104__", "FR_SMALL", "FR_BOARD_C1104", "FR_TINY"},
}
WANT = ["FR_WANT_UART_IRQ", "FR_WANT_DMA", "FR_WANT_ADC_IRQ", "FR_WANT_TIM", "FR_WANT_RTC", "FR_WANT_GPIO_IRQ"]   # the small boards drop what the program does not call: read them all
C_FILES = ["stm32_hal_mspm0.c", "stm32_hal_compat.c", "stm32_ll_mspm0.c", "stm32_hal_extra.c", "stm32_hal_boot.c"]
C_BIG = ["stm32_hal_cortex.c", "stm32_hal_absent.c", "stm32_hal_more.c"]       # built on the boards that are not small
H_FILES = ["stm32_hal_mspm0.h", "stm32_hal_names.h", "stm32_ll_names.h", "stm32_hal_compat.h", "stm32_ll_mspm0.h", "stm32_hal_rcc.h", "stm32_hal_lptim.h", "stm32_hal_more.h", "stm32_hal_cortex.h",
           "stm32_ll_rcc_pre.h", "stm32_ll_rcc_post.h", "stm32_hal_boot.h"]
STR_OR_COMMENT = re.compile(r'"(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])*\'|//[^\n]*|/\*.*?\*/', re.S)
DL = re.compile(r"\b(DL_[A-Za-z0-9_]+|NVIC_[A-Za-z0-9]+|SysTick_Config|delay_cycles)\s*\(")
REGW = re.compile(r"\b([A-Z][A-Z0-9_]+)\s*->\s*([A-Za-z0-9_.\[\]>-]+)\s*(?:\|=|&=|\^=|<<=|=(?!=))")
CALLISH = re.compile(r"\b([A-Za-z_][A-Za-z0-9_]*)\s*\(")
KEYWORDS = {"if", "for", "while", "switch", "return", "sizeof", "else", "do", "case", "defined", "__typeof__", "__attribute__", "asm", "__asm", "typeof"}


def strip_comments(t):
    return STR_OR_COMMENT.sub(lambda m: m.group(0) if m.group(0)[0] in "\"'" else " ", t)


def _eval(expr, D):
    e = strip_comments(expr).strip()
    e = re.sub(r"defined\s*\(\s*(\w+)\s*\)|defined\s+(\w+)", lambda m: "1" if (m.group(1) or m.group(2)) in D else "0", e)
    e = e.replace("&&", " and ").replace("||", " or ")
    e = re.sub(r"!(?!=)", " not ", e)
    e = re.sub(r"\b0[xX][0-9a-fA-F]+[uUlL]*|\b\d+[uUlL]*", lambda m: str(int(re.sub(r"[uUlL]+$", "", m.group(0)), 0)), e)
    e = re.sub(r"\b[A-Za-z_]\w*\b", lambda m: m.group(0) if m.group(0) in ("and", "or", "not") else str(D.get(m.group(0), 0)) if isinstance(D.get(m.group(0), 0), int) else "1", e)
    # the text is the layer's own #if line, reduced above to digits, and/or/not, parentheses and C operators: the whitelist below refuses anything else before eval
    if not re.fullmatch(r"[\d\s()<>=!+\-*/%&|^~]*(?:(?:and|or|not)[\d\s()<>=!+\-*/%&|^~]*)*", e):
        return True
    try:
        return bool(eval(e, {"__builtins__": {}}, {}))
    except Exception:
        return True      # an expression this reader cannot evaluate keeps its branch: a body is listed rather than lost


def active_text(path, D, include_dir, depth=0):
    """The file's text with the preprocessor branches that are off for the board removed; local .inc files inlined where they are included;
    object-like defines add to D as they go by. Function-like #defines are returned separately as (name, body) pairs."""
    macros = {}
    out = []
    try:
        raw = open(path, errors="replace").read()
    except OSError:
        return "", macros
    raw = raw.replace("\\\r\n", " ").replace("\\\n", " ")
    raw = re.sub(r"/\*.*?\*/", lambda m: "\n" * m.group(0).count("\n"), raw, flags=re.S)
    stack = []                                           # (this branch active, any branch of this #if taken, parent active)
    on = True
    for line in raw.split("\n"):
        m = re.match(r"\s*#\s*(\w+)\s*(.*)", line)
        if not m:
            if on: out.append(line)
            continue
        d, rest = m.group(1), m.group(2)
        if d in ("if", "ifdef", "ifndef"):
            c = _eval(rest, D) if d == "if" else (rest.split()[0] in D if rest.split() else False) if d == "ifdef" else (rest.split()[0] not in D if rest.split() else True)
            stack.append((on and c, c, on)); on = on and c
        elif d == "elif" and stack:
            a, taken, par = stack[-1]
            c = (not taken) and _eval(rest, D)
            stack[-1] = (par and c, taken or c, par); on = par and c
        elif d == "else" and stack:
            a, taken, par = stack[-1]
            stack[-1] = (par and not taken, True, par); on = par and not taken
        elif d == "endif" and stack:
            on = stack.pop()[2]
        elif not on:
            continue
        elif d == "define":
            mm = re.match(r"(\w+)\(([^)]*)\)\s*(.*)", rest)
            if mm: macros[mm.group(1)] = mm.group(3)
            else:
                mo = re.match(r"(\w+)\s*(.*)", rest)
                if mo:
                    v = mo.group(2).strip()
                    D[mo.group(1)] = int(re.sub(r"[uUlL]+$", "", v), 0) if re.fullmatch(r"(0[xX][0-9a-fA-F]+|\d+)[uUlL]*", v) else (v or 1)
                    macros.setdefault("@" + mo.group(1), v)
        elif d == "undef":
            D.pop(rest.strip(), None)
        elif d == "include" and depth < 4:
            mi = re.match(r'"([^"]+\.inc)"', rest.strip())
            if mi:
                t, mc = active_text(os.path.join(include_dir, mi.group(1)), D, include_dir, depth + 1)
                out.append(t); macros.update(mc)
    return "\n".join(out), macros


def functions(text):
    """{name: {"body": text, "static": bool}} for every function definition at brace depth 0 of the (comment- and directive-free) text."""
    fn = {}
    i, n, depth = 0, len(text), 0
    start = 0
    while i < n:
        c = text[i]
        if c == "{" and depth == 0:
            j = i - 1
            while j >= 0 and text[j].isspace(): j -= 1
            name = None
            if j >= 0 and text[j] == ")":
                k, lvl = j, 0
                while k >= 0:
                    if text[k] == ")": lvl += 1
                    elif text[k] == "(":
                        lvl -= 1
                        if lvl == 0: break
                    k -= 1
                mm = re.search(r"([A-Za-z_]\w*)\s*$", text[max(0, k - 120):k])
                if mm and mm.group(1) not in KEYWORDS: name = mm.group(1)
            lvl, k = 0, i
            while k < n:
                if text[k] == "{": lvl += 1
                elif text[k] == "}":
                    lvl -= 1
                    if lvl == 0: break
                k += 1
            if name and name not in fn:
                head = text[max(start, i - 400):i]
                fn[name] = {"body": text[i + 1:k], "static": bool(re.search(r"\bstatic\b", head))}
            i = k + 1; start = i
            continue
        if c == ";" and depth == 0: start = i + 1
        i += 1
    return fn


TICK_NOTE = "reads or advances the tick count (uwTick); SysTick_Handler calls HAL_IncTick, and HAL_Init sets SysTick up with SysTick_Config (HAL_InitTick)"
TICK_CALLS = {"HAL_GetTick", "HAL_IncTick", "HAL_Delay", "HAL_GetTickFreq", "HAL_GetTickPrio"}


VOID_ARG = re.compile(r"\(\s*void\s*\)\s*(?:\(\s*[\w.>-]+\s*\)|[\w.>-]+)\s*[;,]?")
NO_EFFECT = "accepted with no effect: the body is empty or returns OK"

def no_dl_note(name, body, regs):
    """What a layer body that makes no DL_ call is, so the plan can say what replaces it."""
    if regs: return "the body makes no DL_ call (direct register writes: %s)" % ", ".join(sorted(regs))
    b = VOID_ARG.sub(" ", body)                                   # (void)h; and ((void)(a0), x) say nothing
    b = re.sub(r"\(\s*void\s*\)\s*0", " ", b)
    b = re.sub(r"do\s*\{\s*\}\s*while\s*\(\s*0\s*\)", " ", b)
    left = re.sub(r"[\s(),;]", "", b)
    if left in ("", "returnHAL_OK"):
        if re.search(r"IRQHandler$", name): return "an empty handler: the layer's own interrupt vector does the work and calls the HAL callbacks; a native handler replaces both"
        return NO_EFFECT
    if left in ("0", "return0", "RESET", "returnRESET"): return "always reads as 0: the layer keeps no such flag; code that waits for it to be set never sees it"
    return "keeps or reads the layer's own record (no hardware access): the native code holds this value itself"


DEV_HDR = {"mspm0g3507": "mspm0g350x.h", "mspm0g3519": "mspm0g351x.h", "mspm0g5187": "mspm0g518x.h", "mspm0l2228": "mspm0l222x.h", "mspm0l1306": "mspm0l130x.h", "mspm0c1104": "mspm0c110x.h"}


def sdk_defines(board):
    """The names the SDK's device header defines for the chip (TIMG8_BASE and so on): the layer's #if lines ask for them. Empty when the SDK is not found."""
    try:
        sdk, _ = frl_port.tools()
        t = open(os.path.join(sdk, "source", "ti", "devices", "msp", "m0p", DEV_HDR[board]), errors="replace").read()
    except Exception:
        return {}
    return {m: 1 for m in re.findall(r"^\s*#\s*define\s+(\w+)", t, re.M)}


class Layer:
    """What the layer's sources say, for one board."""
    def __init__(self, board, routed=False, extra=()):
        """extra: more switches that are on in this build: "NAME" or "NAME=1" (the feature flags of the project's calls, the route switches its st_pinmap.h defines)."""
        self.board = board
        D = sdk_defines(board)
        D.update({k: 1 for k in BOARD_DEFS[board]})
        D.update({k: 1 for k in WANT})
        D.update({x.split("=")[0]: 1 for x in extra})
        D["USE_HAL_DRIVER"] = 1
        if routed: D["FR_ST_ROUTES"] = 1; D["FR_ST_PINMAP"] = 1
        self.D = D
        self.macros, self.funcs, self.file_of = {}, {}, {}
        small = "FR_SMALL" in D
        for h in H_FILES:
            p = os.path.join(LAYER, h)
            if os.path.exists(p):
                t, m = active_text(p, D, LAYER); self._add(h, t, m)
        incdir = os.path.join(LAYER, "include")
        for h in sorted(os.listdir(incdir)) if os.path.isdir(incdir) else []:
            if h.endswith(".h"):
                t, m = active_text(os.path.join(incdir, h), D, LAYER); self._add("include/" + h, t, m)
        for c in C_FILES + ([] if small else C_BIG) + (["stm32_hal_small.c"] if small else []):
            t, m = active_text(os.path.join(LAYER, c), D, LAYER); self._add(c, t, m)

    def _add(self, fname, text, macros):
        for k, v in macros.items():
            self.macros.setdefault(k, v)             # "@NAME" keys are the object-like defines (the instance map reads them)
        text = "\n".join(l for l in text.split("\n") if not re.match(r"\s*#", l))
        text = strip_comments(text)
        for name, f in functions(text).items():
            if name not in self.funcs: self.funcs[name] = f; self.file_of[name] = fname
        # macro-wrapped definitions at file level: I2C_ASYNC(HAL_I2C_x(args), CALL, CB)
        for m in re.finditer(r"^\s*([A-Z][A-Z0-9_]+)\(\s*([A-Za-z_]\w*)\(", text, re.M):
            if m.group(1) in self.macros and m.group(2) not in self.funcs:
                eol = text.find("\n", m.start()); eol = len(text) if eol < 0 else eol
                self.funcs[m.group(2)] = {"body": text[m.start():eol] + " " + self.macros[m.group(1)], "static": False}
                self.file_of[m.group(2)] = fname

    def body_of(self, name):
        if name in self.funcs: return self.funcs[name]["body"], self.file_of[name], "function"
        if name in self.macros: return self.macros[name], "header", "macro"
        return None, None, None

    def dl_calls(self, name):
        """{"found": bool, "calls": [{"call","via"}], "regs": [...], "where": file, "kind": ..., "note": str}"""
        body, where, kind = self.body_of(name)
        if body is None:
            return {"found": False, "calls": [], "regs": [], "where": None, "kind": None, "note": "no body or macro of this name in the layer sources for this board"}
        calls, regs, seen = {}, {}, {name}

        def walk(nm, b, via, lvl):
            for m in DL.finditer(b):
                calls.setdefault(m.group(1), via)
            for m in REGW.finditer(b):
                regs.setdefault(m.group(1) + "->" + m.group(2).split("[")[0], via)
            if lvl >= 2: return
            for m in CALLISH.finditer(b):
                h = m.group(1)
                if h in seen or h in KEYWORDS or h.startswith("DL_") or h.startswith("NVIC_"): continue
                hb, _, hk = self.body_of(h)
                if hb is None: continue
                seen.add(h)
                walk(h, hb, (via + " > " if via else "") + h, lvl + 1)
        walk(name, body, "", 0)
        note = "" if calls else TICK_NOTE if name in TICK_CALLS else no_dl_note(name, body, regs)
        return {"found": True, "calls": [{"call": c, "via": v} for c, v in sorted(calls.items())], "regs": sorted(regs), "where": where, "kind": kind, "note": note}

    def vectors(self):
        """Interrupt handlers the layer defines for this board while it is linked."""
        return sorted(n for n in self.funcs if re.fullmatch(r"[A-Z0-9_]+_IRQHandler|SysTick_Handler|HardFault_Handler|PendSV_Handler|SVC_Handler", n)
                      and not n.startswith("HAL_"))


# ----------------------------------------------------------------------------------------------- the project
FAMILIES = [("GPIO", r"GPIO"), ("UART", r"UART|USART"), ("I2C", r"I2C"), ("SPI", r"SPI"), ("TIM", r"TIM|LPTIM"), ("ADC", r"ADC"), ("DMA", r"DMA"), ("RCC/clock", r"RCC|PWR"),
            ("flash", r"FLASH"), ("watchdog", r"IWDG|WWDG"), ("RTC", r"RTC"), ("NVIC/tick", r"NVIC|Delay|Tick|HAL_Init|SYSTICK|SysTick|MspInit")]
INST = re.compile(r"\b(LPUART\d|USART\d|UART\d+|I2C\d|SPI\d|TIM\d+|LPTIM\d|ADC\d|DAC\d?|DMA\d|IWDG|WWDG|RTC|GPIO[A-K])\b")


def family(call):
    n = re.sub(r"^(__)?(HAL|LL|BSP)_", "", call)
    for f, rx in FAMILIES:
        if re.match(rx, n) or re.search(r"_(%s)_" % rx, n + "_"): return f
    return "other"


def project(root, ioc):
    """The tool's own view of the project: frl_port.intake when there is a CubeMX file, else every .c file below the folder."""
    try:
        pj = frl_port.intake(root, ioc)
        pj["has_ioc"] = True
        return pj
    except frl_port.Stop as s:
        if "no .ioc" not in str(s): raise
    srcs = []
    for d, dirs, files in os.walk(root):
        dirs[:] = sorted(x for x in dirs if x not in frl_port.SKIP_DIRS)
        srcs += [os.path.join(d, f) for f in sorted(files) if f.endswith(".c")]
    return {"root": os.path.abspath(root), "proj": os.path.abspath(root), "srcs": srcs, "has_ioc": False, "mcu": "no CubeMX file", "props": {}, "ioc": None, "defs": [], "cpp": []}


def own_functions(pj):
    """{function name: file} for the project's own function definitions (a rough scan: a name at the start of a line before a body)."""
    out = {}
    for f in pj["srcs"]:
        t = strip_comments(open(f, errors="replace").read())
        t = "\n".join(l for l in t.split("\n") if not re.match(r"\s*#", l))
        for name in functions(t):
            out.setdefault(name, os.path.relpath(f, pj["proj"]))
    return out


def per_file(pj):
    own = own_functions(pj)
    rows = {}
    for f in pj["srcs"]:
        rel = os.path.relpath(f, pj["proj"])
        t = strip_comments(open(f, errors="replace").read())
        t_nopp = "\n".join(l for l in t.split("\n") if not re.match(r"\s*#", l))
        calls = {}
        for ln, line in enumerate(t.split("\n"), 1):
            for n in frl_port.CALL.findall(line):
                calls.setdefault(n, []).append(ln)
        defined_here = set(functions(t_nopp))
        calls = {n: v for n, v in calls.items() if n not in defined_here}   # the project's own callbacks and Msp functions are its code, not calls into the layer
        fan = sorted({o for o in {m.group(1) for m in CALLISH.finditer(t_nopp)} if o in own and own[o] != rel and o not in defined_here})
        fan_files = sorted({own[o] for o in fan})
        insts = sorted(set(INST.findall(t_nopp)))
        rows[rel] = {"file": rel, "calls": {n: len(v) for n, v in sorted(calls.items())}, "first_line": {n: v[0] for n, v in calls.items()},
                     "sites": sum(len(v) for v in calls.values()), "instances": insts, "calls_other_files": fan_files, "fan_out": len(fan_files)}
    return rows


def parse_pinmap(path):
    """{ST name: {"block", "note"}} and the GPIO moves from a st_pinmap.h."""
    t = open(path, errors="replace").read()
    inst = {}
    for m in re.finditer(r'#define FR_ST_(\w+)_TI_BLOCK\s+"(\w+)"', t): inst[m.group(1)] = {"block": m.group(2), "note": "st_pinmap.h"}
    for m in re.finditer(r"/\*\s*(\w+) -> (\w+): ([^*]*?)\*/", t):
        d = inst.setdefault(m.group(1), {"block": m.group(2), "note": "st_pinmap.h route"})
        d["block"] = m.group(2); d["note"] = "st_pinmap.h route: " + m.group(3).strip()
    pins = [{"st": "P%s%d" % (a, int(b)), "ti": "P%s%d" % (c, int(d))} for a, b, c, d in re.findall(r"\{'(\w)', (\d+), '(\w)', (\d+)\}", t)]
    return inst, pins


def fixed_block(layer, name, depth=0):
    """The chip block the layer's own header maps an ST instance name to (no pin step needed), or None."""
    b = layer.macros.get("@" + name)
    if b is None or depth > 4: return None
    m = re.search(r"\b((?:UART|UC|SPI|I2C|TIM[GA]|ADC|DMA|LPTIM|WWDT|RTC)\w*?)_BASE\b|\b(FR_UART\d)\b", b)
    if m:
        if m.group(2): return fixed_block(layer, m.group(2), depth + 1)
        return m.group(1)
    m = re.fullmatch(r"\(?\s*(\w+)\s*\)?", b.strip())
    return fixed_block(layer, m.group(1), depth + 1) if m and m.group(1) != name else None


def route_switches(pinmap):
    """The route switches st_pinmap.h turns on (FR_ST_ROUTES, FR_ST_TIM_ROUTES, FR_ST_TIM_ROUTES_V2, FR_ST_ADC_ROUTES ...): the layer's text under them is what the build compiles."""
    return re.findall(r"^\s*#\s*define\s+(FR_ST_\w*ROUTES\w*)\b", open(pinmap, errors="replace").read(), re.M)


# ----------------------------------------------------------------------------------------------- the plan
def build_plan(root, board, out, ioc=None):
    pj = project(root, ioc)
    os.makedirs(out, exist_ok=True)
    inst_map, pin_moves, pin_note = {}, [], "no st_pinmap.h: the project has no CubeMX file, or the pin step did not run"
    routed = False
    switches = [f[2:] for f in frl_port.feature_flags(frl_port.used_calls(pj))]      # -DFR_WANT_ENC=1 ...: what build.sh adds for the calls this project makes
    if pj.get("has_ioc"):
        try:
            import ioc2ti
            pinout = os.path.join(out, "pins")
            pins, _, _, _ = ioc2ti.convert(pj["ioc"], board, pinout, "port", vcp=frl_port.console_uart(pj), force={})
            routed = board in ioc2ti.ROUTED_BOARDS
            pm = os.path.join(pinout, "st_pinmap.h")
            if os.path.exists(pm):
                inst_map, pin_moves = parse_pinmap(pm)
                switches += route_switches(pm)
                pin_note = "st_pinmap.h written by the pin step for %s (%s)" % (board, "routes: each UART, I2C and SPI instance has its own block" if routed else "no routes on this board: the layer's fixed map applies")
        except Exception as e:                                 # the plan is still worth having without the pin step
            pin_note = "the pin step stopped: %s" % str(e)[:200]
    L = Layer(board, routed, switches)
    files = per_file(pj)
    names = sorted({n for r in files.values() for n in r["calls"]})
    resolved = {n: L.dl_calls(n) for n in names}
    works = frl_port.proven_calls()
    for rel, r in files.items():
        r["families"] = sorted({family(n) for n in r["calls"]})
        r["distinct"] = len(r["calls"])
        r["blocks"] = []
        for i in r["instances"]:
            key = i
            if i in inst_map: b, src = inst_map[i]["block"], inst_map[i]["note"]
            else:
                fb = fixed_block(L, i); b, src = (fb, "the layer's fixed map") if fb else (None, "")
                if i.startswith("GPIO"): b, src = (i, "same port name") if i in ("GPIOA", "GPIOB") else (None, "no such port on the chip: the pin step moves its pins" if pin_moves else "no such port on the chip")
            r["blocks"].append({"st": key, "ti": b or "none found", "source": src or "no mapping found in the layer header or st_pinmap.h"})
    with_calls = [r for r in files.values() if r["calls"]]
    order = sorted(with_calls, key=lambda r: (r["fan_out"], r["distinct"], r["sites"], r["file"]))
    plan = {
        "project": os.path.basename(os.path.abspath(root)), "board": board, "mcu": pj.get("mcu", ""), "has_cubemx_file": bool(pj.get("has_ioc")),
        "pin_note": pin_note, "files": files, "order": [r["file"] for r in order], "calls": {
            n: {"dl_calls": resolved[n]["calls"], "registers": resolved[n]["regs"], "found": resolved[n]["found"], "where": resolved[n]["where"], "note": resolved[n]["note"],
                "ran_on_a_board": n in works} for n in names},
        "layer_vectors": L.vectors(), "pin_moves": pin_moves,
        "no_calls": sorted(r["file"] for r in files.values() if not r["calls"]),
    }
    json.dump(plan, open(os.path.join(out, "native-plan.json"), "w"), indent=1, sort_keys=True)
    open(os.path.join(out, "NATIVE-PLAN.md"), "w").write(render(plan))
    return plan


def _dl_cell(c):
    if not c["found"]: return "none found (%s)" % c["note"]
    if not c["dl_calls"]: return "none found (%s)" % c["note"]
    parts = []
    for x in c["dl_calls"]:
        parts.append(x["call"] + (" (via %s)" % x["via"] if x["via"] else ""))
    return ", ".join(parts)


def render(p):
    n_files = len([f for f in p["files"].values() if f["calls"]])
    n_calls = len(p["calls"])
    none = [n for n, c in p["calls"].items() if not c["dl_calls"]]
    kind = lambda n: ("tick" if n in TICK_CALLS else "no effect" if "no effect" in p["calls"][n]["note"] else "handler" if "empty handler" in p["calls"][n]["note"] else
                      "zero" if "always reads as 0" in p["calls"][n]["note"] else "record" if "own record" in p["calls"][n]["note"] else "other")
    k = {x: len([n for n in none if kind(n) == x]) for x in ("no effect", "tick", "handler", "zero", "record", "other")}
    L = ["# Native plan: %s on %s" % (p["project"], p["board"]), ""]
    L += ["%d of %d source files call the layer (%d different HAL, LL or BSP calls). For %d of the calls no DL_ call was found in the layer's body (%d accepted with no effect, %d tick calls, %d empty handlers, %d that always read as 0, "
          "%d that keep or read the layer's own record, %d others); those are marked below. "
          "Convert the files in the order of the table: each file is one step, the rest stay on the layer, and the program's own checks stay green."
          % (n_files, len(p["files"]), n_calls, len(none), k["no effect"], k["tick"], k["handler"], k["zero"], k["record"], k["other"]), ""]
    L += ["Project: %s. %s." % (p["mcu"] or "unknown MCU", p["pin_note"]), ""]
    L += ["## Order", "", "Files that call no other file of the project come first, then the fewest distinct calls, then the fewest call sites.", "",
          "| Step | File | Distinct calls | Call sites | Calls other project files | ST instances | Families |", "|---|---|---|---|---|---|---|"]
    for k, rel in enumerate(p["order"], 1):
        r = p["files"][rel]
        L.append("| %d | `%s` | %d | %d | %s | %s | %s |" % (k, rel, r["distinct"], r["sites"], ", ".join("`%s`" % x for x in r["calls_other_files"]) or "none", ", ".join(r["instances"]) or "none", ", ".join(r["families"])))
    if p["no_calls"]:
        L += ["", "No HAL, LL or BSP call (nothing to convert): " + ", ".join("`%s`" % f for f in p["no_calls"]) + "."]
    L += ["", "## What the layer keeps while any file still calls it", "",
          "Last step: when the final file is native, the layer, its start-up files and these vectors go, and the program supplies its own clock set-up, tick and handlers.", "",
          "Interrupt handlers the layer defines on this board (a native handler of the same name fails at link while the layer is linked): " + (", ".join("`%s`" % v for v in p["layer_vectors"]) or "none found") + ".", "",
          "Other services the layer owns while linked: the HAL tick (`HAL_Init`, SysTick, `HAL_GetTick`, `HAL_Delay`), the clock it read at `HAL_Init`, power for GPIO ports A and B, and DMA channels for the UART and memory-to-memory calls. Details and the runs behind them: NATIVE.md.", ""]
    L += ["## Files", ""]
    for rel in p["order"]:
        r = p["files"][rel]
        L += ["### `%s`" % rel, ""]
        if r["blocks"]:
            L += ["| ST instance | TI block | From |", "|---|---|---|"] + ["| %s | %s | %s |" % (b["st"], b["ti"], b["source"]) for b in r["blocks"]] + [""]
        L += ["| ST call | Uses | First line | DL_ and CMSIS calls the layer makes | Ran on a board |", "|---|---|---|---|---|"]
        for n, k in r["calls"].items():
            c = p["calls"][n]
            L.append("| `%s` | %d | %d | %s | %s |" % (n, k, r["first_line"][n], _dl_cell(c).replace("|", "/"), "yes" if c["ran_on_a_board"] else "no"))
        L.append("")
    if p["pin_moves"]:
        L += ["## Pin moves from the pin step", "", "ST pin to TI pin: " + ", ".join("%s to %s" % (m["st"], m["ti"]) for m in p["pin_moves"]) + ".", ""]
    L += ["## Limits", "",
          "- The DL_ calls come from reading the layer's C text for this board: `#if` branches are evaluated for the board and its feature switches; an expression the tool cannot read keeps its branch.",
          "- A call is followed into the functions and macros it names, two levels deep. A call through a function pointer, or three levels down, is not followed.",
          "- \"None found\" means the tool found no body or no DL_ call, not that the layer does nothing. A direct register write is listed where it was seen.",
          "- The order is a reading of the source text: it does not know which files share a handle through a global.",
          "- \"Ran on a board\" is the call table's word (`docs/porting/stm32-hal.md`), not a test of this project.", ""]
    return "\n".join(L)


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("project"); ap.add_argument("--to", required=True, choices=sorted(BOARD_DEFS)); ap.add_argument("--out", required=True); ap.add_argument("--ioc")
    a = ap.parse_args(argv)
    plan = build_plan(a.project, a.to, os.path.abspath(a.out), a.ioc)
    print("%s: %d files call the layer, order: %s" % (plan["project"], len(plan["order"]), ", ".join(plan["order"][:8])))
    print("wrote %s and %s" % (os.path.join(a.out, "NATIVE-PLAN.md"), os.path.join(a.out, "native-plan.json")))
    return 0


if __name__ == "__main__":
    sys.exit(main())
