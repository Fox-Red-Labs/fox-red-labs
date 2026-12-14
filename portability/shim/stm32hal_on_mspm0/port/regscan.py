#!/usr/bin/env python3
"""regscan.py: every place a project's own files touch an ST register directly, and what the layer does with it.

    python3 regscan.py <file-or-folder> ...        (prints the table; `frl port` calls scan() with the compile results)

A touch is one of:
  arrow    `USART2->ISR`, `hi2c1.Instance->ISR`, `p->CCR1` where p is declared as a `*_TypeDef *`, `SysTick->CTRL`
  macro    a `__HAL_*` macro that writes (or reads) a register: `__HAL_TIM_SET_COMPARE`, `__HAL_UART_ENABLE_IT`, `__HAL_RCC_GPIOA_CLK_ENABLE`
  flag     a flag name the chip cannot report (`I2C_ISR_BERR`): it compiles as 0, so the test is never true
  address  a raw ST address: `*(volatile uint32_t *)0x40021000`, `(GPIO_TypeDef *)GPIOA_BASE`
Struct fields of a HAL handle (`hspi.Init.Mode`, `huart.State`) are not touches: only an `->` on an ST register block, or a name from the lists above, is.

Each touch gets one class:
  carried      the layer acts on it (REGISTERS.md: the live fields, the SPI speed change through CR1, the CMSIS core registers; a macro with a body)
  does-nothing it compiles and the layer does nothing with it (the dangerous case; see below for how it is told)
  raw-address  a literal peripheral address (`*(volatile uint32_t *)0x40021000`, `(GPIO_TypeDef *)GPIOA_BASE`): it compiles and it RUNS, at that address on the chip, where the chip's
               map is not ST's: it can write another register, read something unrelated or fault. Unsafe and not verified; never reported as "does nothing"
  no-compile   the compiler stops on it (the compile result of the check pass, or what REGISTERS.md says where the compiler never looked: a macro body, code under #if)
  unchecked    it compiles and the layer headers do not say what it does

How `does-nothing` is told: (1) a macro whose body in the layer's headers is empty, `(void)0` or only returns HAL_OK; (2) a flag name the generated flag header defines as 0;
(3) `MODIFY_REG(x->CR1, ...)` on an SPI instance whose new value is not one `SPI_BAUDRATEPRESCALER_n` name (`fr_spi_cr1_modify` returns without writing).
A raw ST address is its own class, `raw-address`, because the access is carried out at that address. Limits: only text is read, so code under `#if 0` or an undefined `#ifdef` is scanned like any other, a pointer that is not declared with a `*_TypeDef *` type in the same file
is not followed, and a register reached through a macro the project defines is found at its definition, not at each use."""
import os, re, sys

HERE = os.path.dirname(os.path.abspath(__file__))
LAYER = os.path.dirname(HERE)

PERIPH_RX = (r"(?:LP)?U?S?ART\d*|I2C\d+|SPI\d+|TIM\d+|ADC\d*|DAC\d*|DMA\d+(?:_(?:Channel|Stream)\d+)?|GPIO[A-K]|RCC|PWR|FLASH|EXTI|SYSCFG|RTC|IWDG|WWDG|CRC|FDCAN\d*|CAN\d*|"
             r"USB\w*|OTG\w*|COMP\d*|OPAMP\d*|LPTIM\d+|AFIO|DBGMCU|FMC\w*|SDIO|QUADSPI|HRTIM\d*|TAMP|SAI\d*|I2S\d*|DCMI|CEC|LTDC|SDMMC\d*|OCTOSPI\d*")
CORE_RX = r"SysTick|NVIC|SCB|DWT|CoreDebug|ITM|MPU|FPU"
ARROW = re.compile(r"(?<![\w.>])(" + PERIPH_RX + "|" + CORE_RX + r")\s*->\s*([A-Za-z_]\w*)")
HANDLE = re.compile(r"\b([A-Za-z_]\w*)\s*(?:\.|->)\s*Instance\s*->\s*([A-Za-z_]\w*)")
ROUTE = re.compile(r"\b(\w+)\s*(?:\.|->)\s*Instance\s*=\s*(\w+)\s*;")
PTRDECL = re.compile(r"\b(\w+)_TypeDef\s*\*\s*(?:const\s+)?(\w+)")
ADDR = re.compile(r"\*\s*\(\s*(?:volatile\s+|__IO\s+|__O\s+|__I\s+)*u?int(?:8|16|32)_t\s*\*\s*\)\s*\(?\s*(0x[45][0-9A-Fa-f]{7}|\w+_BASE\w*)|\(\s*\w+_TypeDef\s*\*\s*\)\s*\(?\s*(\w+_BASE\w*|0x[45][0-9A-Fa-f]{7})")
HALMACRO = re.compile(r"(?<![\w])(__HAL_[A-Z0-9_]+)\s*\(")
REGMACROS = ("READ_REG", "WRITE_REG", "MODIFY_REG", "SET_BIT", "CLEAR_BIT", "READ_BIT", "CLEAR_REG", "HAL_IS_BIT_SET", "HAL_IS_BIT_CLR")
WRITE_VERB = re.compile(r"(^|_)(ENABLE|DISABLE|SET|CLEAR|RESET|FORCE|RELEASE|CONFIG|TOGGLE|WRITE|REMAP|SELECT|START|STOP|SLEEP)(_|$)")
READ_VERB = re.compile(r"(^|_)(GET|IS)(_|$)")
SKIP_MACROS = {"__HAL_LINKDMA", "__HAL_LOCK", "__HAL_UNLOCK"}
HARMLESS = re.compile(r"^__HAL_(RCC_\w+_CLK_(ENABLE|DISABLE|SLEEP_ENABLE|SLEEP_DISABLE)|RCC_\w+_(FORCE|RELEASE)_RESET|AFIO_REMAP\w*|RCC_SYSCFG_CLK_\w+|PWR_VOLTAGESCALING_CONFIG)$")
NO_VOLTAGE_SCALE = "accepted with no effect; the MSPM0 has no core-voltage setting to carry it to (DriverLib SYSCTL has none)"
KIND = [(r"^(?:LP)?U?S?ART\d*$", "UART"), (r"^I2C\d+$", "I2C"), (r"^SPI\d+$", "SPI"), (r"^TIM\d+$", "TIM"), (r"^GPIO", "GPIO"), (r"^ADC", "ADC"), (r"^DAC", "DAC"), (r"^DMA", "DMA"),
        (r"^(FD)?CAN", "CAN"), (r"^(USB|OTG)", "USB"), (r"^RTC$", "RTC"), (r"^(SysTick|NVIC|SCB|DWT|CoreDebug|ITM|MPU|FPU)$", "CORE")]
HANDLE_KIND = [(r"^h?(lp)?u?s?art", "UART"), (r"^hi2c", "I2C"), (r"^hspi", "SPI"), (r"^htim", "TIM"), (r"^hadc", "ADC"), (r"^hdac", "DAC"), (r"^hdma", "DMA"), (r"^h(fd)?can", "CAN"),
               (r"^hrtc", "RTC"), (r"^hiwdg", "IWDG"), (r"^hcrc", "CRC"), (r"^hpcd|^husb", "USB")]
TYPEDEF_KIND = {"USART": "UART", "UART": "UART", "LPUART": "UART", "I2C": "I2C", "SPI": "SPI", "TIM": "TIM", "GPIO": "GPIO", "ADC": "ADC", "DAC": "DAC", "DMA_Channel": "DMA",
                "DMA_Stream": "DMA", "DMA": "DMA", "RCC": "RCC", "RTC": "RTC", "CAN": "CAN", "FDCAN": "CAN", "SysTick": "CORE", "NVIC": "CORE", "SCB": "CORE"}


def mask(t):
    """Comments and string contents become spaces; every newline stays, so a position still gives its line."""
    def blank(m):
        s = m.group(0)
        if s[0] in "\"'": return s[0] + re.sub(r"[^\n]", " ", s[1:-1]) + s[-1] if len(s) > 1 else s
        return re.sub(r"[^\n]", " ", s)
    return re.sub(r"/\*.*?\*/|//[^\n]*|\"(?:\\.|[^\"\\\n])*\"|'(?:\\.|[^'\\\n])*'", blank, t, flags=re.S)


_LIVE = {}
def live_fields(layer=LAYER):
    """The ST register fields the layer maps onto chip registers: the fields of stm32_hal_regs.h's structures that are not marked FR_DEAD. {kind: {field}}."""
    if _LIVE: return _LIVE
    try:
        with open(os.path.join(layer, "stm32_hal_regs.h"), errors="replace") as fh: t = fh.read()
    except OSError: return _LIVE
    for tname, kind in (("USART_TypeDef", "UART"), ("I2C_TypeDef", "I2C")):
        blocks = re.findall(r"typedef struct \{((?:(?!typedef struct).)*?)\}\s*" + tname + ";", t, re.S)
        if not blocks: continue
        b = blocks[0]
        dead = set(re.findall(r"FR_DEAD\((?:\"[^\"]*\"\s*)+\)\s*volatile\s+(?:const\s+)?uint32_t\s+(\w+)", b))
        _LIVE[kind] = {f for f in re.findall(r"uint32_t\s+(\w+)\s*;", b) if f not in dead}
    return _LIVE


_ZERO = {}
def zero_flags(layer=LAYER):
    """Names the generated flag header defines as 0: an event the chip cannot report."""
    if _ZERO: return _ZERO
    try:
        with open(os.path.join(layer, "stm32_hal_regflags.h"), errors="replace") as fh: t = fh.read()
    except OSError: return _ZERO
    for m in re.finditer(r"^#define\s+(\w+)\s+0u?\b", t, re.M): _ZERO[m.group(1)] = True
    return _ZERO


def kind_of(name):
    for rx, k in KIND:
        if re.match(rx, name): return k
    return None

def kind_of_handle(h):
    for rx, k in HANDLE_KIND:
        if re.match(rx, h.lower()): return k
    return None


def split_args(s):
    out, depth, cur = [], 0, ""
    for ch in s:
        if ch in "([{": depth += 1
        elif ch in ")]}": depth -= 1
        if ch == "," and depth == 0: out.append(cur.strip()); cur = ""
        else: cur += ch
    out.append(cur.strip())
    return out

def call_args(text, open_paren):
    """The text between the parenthesis at `open_paren` and its mate."""
    depth = 0
    for i in range(open_paren, min(len(text), open_paren + 600)):
        if text[i] == "(": depth += 1
        elif text[i] == ")":
            depth -= 1
            if depth == 0: return text[open_paren + 1:i]
    return text[open_paren + 1:open_paren + 200]


def scan_text(path, raw, routes, errors, header_kind, layer=LAYER):
    """Touches in one file. routes: {handle name: ST instance} from the whole project. errors: {(abs path, line): message} from the compile pass (or None)."""
    t = mask(raw)
    lines = raw.split("\n")
    line_of = lambda pos: t.count("\n", 0, pos) + 1
    snippet = lambda ln: re.sub(r"\s+", " ", lines[ln - 1].strip())[:100] if 0 < ln <= len(lines) else ""
    live, zero = live_fields(layer), zero_flags()
    ptrs = {v: TYPEDEF_KIND.get(k) for k, v in PTRDECL.findall(t)}
    out, seen = [], set()

    def add(ln, expr, kind, periph, field, via, access, cls, why, evidence, harmless=False):
        key = (ln, expr)
        if key in seen: return
        seen.add(key)
        out.append({"file": path, "line": ln, "text": snippet(ln), "expr": expr, "peripheral": periph, "field": field, "via": via, "access": access,
                    "class": cls, "why": why, "evidence": evidence, "harmless": harmless, "kind": kind})

    def compiler_says(ln):
        return None if errors is None else errors.get((path, ln))

    def via_of(pos):
        before = t[max(0, pos - 70):pos]
        m = re.search(r"\b([A-Z_]+)\s*\(\s*\(?\s*$", before)
        return m.group(1) if m and m.group(1) in REGMACROS else None

    def access_of(end):
        end += len(re.match(r"(?:\s*\[[^\]]*\])*", t[end:end + 40]).group(0))
        return "write" if re.match(r"\s*(?:\|=|&=|\^=|<<=|>>=|\+=|-=|=(?!=))", t[end:end + 6]) or re.match(r"\s*(\+\+|--)", t[end:end + 4]) else "read"

    def classify_field(ln, kind, field, via, pos, periph):
        err = compiler_says(ln)
        if err:
            return "no-compile", "the compiler stops here: " + err[:110], "compiler"
        if kind == "CORE":
            if periph in ("DWT", "CoreDebug"):
                if field == "CYCCNT": return "carried", "the layer counts CPU cycles from SysTick (stm32_hal_compat.h)", "layer header"
                return "does-nothing", f"{periph}->{field} is a RAM variable here: the Cortex-M0+ has no {periph}", "layer header"
            if periph == "SysTick": return "carried", "a real CMSIS core register; the layer's tick runs on SysTick, so a write to LOAD, VAL or CTRL changes the tick", "CMSIS"
            return "carried", "a real CMSIS core register", "CMSIS"
        if field == "CR1" and kind in ("SPI", None) and via == "MODIFY_REG":
            j = t.rfind("MODIFY_REG", 0, pos)
            a = split_args(call_args(t, t.index("(", j))) if j >= 0 else []
            if len(a) >= 3 and "SPI_BAUDRATEPRESCALER_" in a[2]:
                return "carried", "MODIFY_REG(...CR1, ..., SPI_BAUDRATEPRESCALER_n) sets the SPI bit rate (REGISTERS.md)", "REGISTERS.md"
            if kind == "SPI" or kind is None:
                return "does-nothing", "MODIFY_REG on an SPI CR1 whose new value is not one SPI_BAUDRATEPRESCALER_n name: the layer returns without writing", "layer source"
        if periph == "EXTI":
            return "does-nothing", "the layer's EXTI block is a RAM copy of ST's registers: the write compiles, lands in the copy and no line is armed; use HAL_GPIO_Init with a GPIO_MODE_IT_* mode (REGISTERS.md)", "layer header"
        if kind in live and field in live[kind]:
            return "carried", f"{kind} {field} is a live field on the chip's own register (REGISTERS.md)", "REGISTERS.md"
        if kind in live:
            return "no-compile", f"{kind} {field} has no counterpart on the chip: the field is declared unavailable (REGISTERS.md, the dead fields)", "REGISTERS.md"
        if kind in ("SPI", "TIM", "GPIO", "RTC", "ADC", "DMA", "CAN", "USB") or periph in ("RCC", "PWR", "FLASH", "EXTI", "SYSCFG", "CRC", "IWDG", "WWDG"):
            return "no-compile", "the instance is the chip's own register block, which has no field of this name (REGISTERS.md)", "REGISTERS.md"
        return "unchecked", "compiles, and the layer headers do not say what it does", "none"

    for m in ARROW.finditer(t):
        ln = line_of(m.start())
        periph, field = m.group(1), m.group(2)
        kind = kind_of(periph)
        via = via_of(m.start())
        cls, why, ev = classify_field(ln, kind, field, via, m.start(), periph)
        add(ln, f"{periph}->{field}", "arrow", periph, field, via, access_of(m.end()), cls, why, ev)
    for m in HANDLE.finditer(t):
        ln = line_of(m.start())
        h, field = m.group(1), m.group(2)
        inst = routes.get(h)
        kind = kind_of(inst) if inst else kind_of_handle(h)
        periph = inst or (kind or "?") + " (handle " + h + ")"
        via = via_of(m.start())
        cls, why, ev = classify_field(ln, kind, field, via, m.start(), inst or h)
        add(ln, f"{h}.Instance->{field}", "arrow", periph, field, via, access_of(m.end()), cls, why, ev)
    for v, k in ptrs.items():
        for m in re.finditer(r"(?<![\w.>])" + re.escape(v) + r"\s*->\s*([A-Za-z_]\w*)", t):
            ln = line_of(m.start())
            if re.match(r"\s*\(", t[m.end():m.end() + 4]): continue
            via = via_of(m.start())
            cls, why, ev = classify_field(ln, k, m.group(1), via, m.start(), v)
            add(ln, f"{v}->{m.group(1)}", "arrow", f"{k or '?'} (pointer {v})", m.group(1), via, access_of(m.end()), cls, why, ev)
    for m in ADDR.finditer(t):
        ln = line_of(m.start())
        a = m.group(1) or m.group(2)
        err = compiler_says(ln)
        acc = "write" if access_of(m.end()) == "write" else "read"
        add(ln, a, "address", a, "", None, acc, "no-compile" if err else "raw-address",
            ("the compiler stops here: " + err[:100]) if err else f"unsafe, not verified: {acc}s a raw address. The access runs at {a} on this chip, where the map is not ST's: it can {acc} another register, something unrelated, or fault",
            "compiler" if err else "layer source")
    for m in HALMACRO.finditer(t):
        n = m.group(1)
        if n in SKIP_MACROS: continue
        w, r = bool(WRITE_VERB.search(n[6:])), bool(READ_VERB.search(n[6:]))
        if not (w or r): continue
        ln = line_of(m.start())
        periph = (n[6:].split("_")[0]) if n[6:] else "?"
        hk = header_kind(n) if header_kind else None
        err = compiler_says(ln)
        harmless = bool(HARMLESS.match(n))
        if err and re.search(re.escape(n) + r"|implicit|undeclared", err):
            cls, why, ev = "no-compile", "the compiler stops here: " + err[:100], "compiler"
        elif hk == "real": cls, why, ev = "carried", "a macro with a body in the layer's headers", "layer header"
        elif hk in ("no-effect", "error"):
            cls, why, ev = "does-nothing", (NO_VOLTAGE_SCALE if harmless and "VOLTAGESCALING" in n else "accepted with no effect; the clock is set in one place, SysConfig" if harmless else
                                         ("the layer's macro gives a fixed 0 or OK: the flag or value is never seen" if r and not w else "the layer's macro is empty or returns OK: the register write does not happen")), "layer header"
        elif hk is None and header_kind is not None: cls, why, ev = "unchecked", "no function-like definition found in the layer's headers (it may be an object-like macro or an inline function)", "none"
        else: cls, why, ev = "unchecked", "the layer headers were not read", "none"
        add(ln, n, "macro", periph, "", None, "write" if w else "read", cls, why, ev, harmless=harmless and cls == "does-nothing")
    if zero:
        for m in re.finditer(r"\b[A-Z][A-Z0-9_]*\b", t):
            n = m.group(0)
            if n in zero:
                ln = line_of(m.start())
                add(ln, n, "flag", "flag", n, None, "read", "does-nothing", "the chip cannot report this event: the name is 0, so a test for it is never true and a clear does nothing", "layer header")
    return out


def project_routes(files):
    routes = {}
    for f in files:
        try:
            with open(f, errors="replace") as fh: t = mask(fh.read())
        except OSError: continue
        for h, i in ROUTE.findall(t): routes.setdefault(h, i)
    return routes


def scan(files, proj, errors=None, header_kind=None, layer=LAYER):
    """files: the project's own .c and .h files (absolute). errors: {(abs path, line): message} from the check pass, or None when it did not run.
    Returns the touches, each with `file` relative to proj."""
    routes = project_routes(files)
    res = []
    for f in sorted(set(files)):
        try:
            with open(f, errors="replace") as fh: raw = fh.read()
        except OSError: continue
        for x in scan_text(f, raw, routes, errors, header_kind, layer):
            x["file"] = os.path.relpath(f, proj) if proj and f.startswith(proj) else f
            res.append(x)
    order = {"no-compile": 0, "raw-address": 1, "does-nothing": 2, "unchecked": 3, "carried": 4}
    res.sort(key=lambda x: (order[x["class"]], x["file"], x["line"]))
    return res


def summary(touches):
    c = {"carried": 0, "does-nothing": 0, "no-compile": 0, "unchecked": 0, "raw-address": 0}
    for x in touches: c[x["class"]] += 1
    c["does-nothing-harmless"] = sum(1 for x in touches if x["class"] == "does-nothing" and x["harmless"])
    c["total"] = len(touches)
    return c


LABEL = {"carried": "carried", "does-nothing": "compiles but does nothing", "no-compile": "does not compile", "unchecked": "compiles, unchecked",
         "raw-address": "unsafe, not verified: raw address"}


def table_rows(touches, limit=60):
    rows = ["| File and line | Touch | Class | What the layer does | Evidence |", "|---|---|---|---|---|"]
    label = LABEL
    for x in touches[:limit]:
        rows.append(f"| `{x['file']}:{x['line']}`<br>`{x['text'].replace('|', chr(92) + '|').replace('`', chr(39))}` | {x['access']} `{x['expr']}`" + (f" via `{x['via']}`" if x["via"] else "") +
                    f" | {label[x['class']]}{' (harmless)' if x['harmless'] else ''} | {x['why']} | {x['evidence']} |")
    if len(touches) > limit: rows.append(f"| {len(touches) - limit} more | | | | |")
    return rows


if __name__ == "__main__":
    fs = []
    for a in sys.argv[1:]:
        if os.path.isdir(a):
            for d, dn, ff in os.walk(a):
                dn[:] = [x for x in dn if x not in ("Drivers", "Middlewares", ".git", "Debug", "Release", "build")]
                fs += [os.path.join(d, f) for f in ff if f.endswith((".c", ".h")) and not re.match(r"(startup_.*|system_stm32.*|syscalls|sysmem)", f)]
        else: fs.append(os.path.abspath(a))
    t = scan(fs, os.getcwd())
    print("\n".join(table_rows(t, 500)), "\n", summary(t))
