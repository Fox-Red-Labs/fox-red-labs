#!/usr/bin/env python3
"""rank.py: sorts the error lines of saved port reports into cause classes and ranks the classes.
usage: rank.py <reports-dir> <projects.json>   (projects.json maps name -> project folder, to read the source line of an access)
Lines left after a suggested patch = the fetched error lines minus the lines the suggestion replaces. Host only, no tool is run."""
import collections, json, os, re, sys

NAMES = "plc f103can modbus watch kiisu ghost g4buck g030fan canal wifi cnc am32bl ledclock cdstep lipow stick openecg qdrive gpstrk".split()
LIBC = {"malloc", "free", "realloc", "calloc", "memcpy", "memset", "strlen", "strcpy", "printf", "sprintf", "snprintf", "atoi", "abs", "qsort", "exit", "strcmp"}
GPIO_MECH = {"BSRR", "BRR", "ODR", "IDR"}


def src(proj, f, ln):
    for base in (proj, ):
        p = os.path.join(base, f)
        if os.path.exists(p):
            try: return open(p, errors="replace").read().split("\n")[ln - 1]
            except IndexError: return ""
    return ""


def classify(e, text):
    m, f = e["msg"], e["file"]
    r = re.match(r"'([^']+)' file not found", m)
    if r:
        h = r.group(1)
        if re.search(r"(^|/)(usbd_|usbh_|usbpd_)\w+\.h$|FreeRTOS|cmsis_os|(^|/)(ff|diskio)\.h$", h): return "middleware header not in repository"
        return "third-party or toolchain header not in repository"
    if "[-Wint-conversion]" in m and "'void *'" in m: return "project bug: NULL used as an integer"
    r = re.search(r"use of undeclared identifier '([a-z_0-9]+)'", m)
    if r and r.group(1) in LIBC: return "C library name used without its header"
    if re.search(r"conflicting types for '(BSP_LED_Init|putc|vApplicationStackOverflowHook)'|redefinition of 'CAN_TypeDef'|too few arguments to function call, single argument 'led'", m): return "name collision with the layer (function or type)"
    if re.search(r"no member named '\w+' in '(LL_\w+InitTypeDef|HRTIM_InitTypeDef)'", m): return "LL or HAL struct field the layer lacks"
    r = re.search(r"no member named '(\w+)' in '(\w+)'", m)
    if r:
        reg, ty = r.groups()
        if ty == "GPIO_Regs": return "register line: GPIO " + ("BSRR/BRR/ODR/IDR (mechanical form not rewritten)" if reg in GPIO_MECH else reg + " (pin mode setup, no equivalent)")
        if ty == "GPTIMER_Regs": return "register line: timer " + reg
        if ty == "CAN_TypeDef": return "no equivalent: CAN"
        if ty == "SPI_TypeDef": return "register line: SPI " + reg
        if ty == "HRTIM_TypeDef": return "no equivalent: HRTIM"
        if ty == "DMA_Channel_TypeDef": return "register line: DMA channel"
        if ty in ("USART_TypeDef",): return "register line: UART " + reg
        if ty == "FR_Opaque_TypeDef":
            for k, c in (("FLASH", "flash"), ("EXTI", "EXTI"), ("LPTIM", "LPTIM"), ("DMA", "DMA"), ("PWR", "PWR"), ("RCC", "RCC")):
                if k in text or k in f.upper(): return "register line: " + c + " (no equivalent)"
            if reg in ("IMR", "RTSR", "FTSR", "PR", "IMR1"): return "register line: EXTI (no equivalent)"
            if reg in ("ISR", "IFCR") : return "register line: DMA (no equivalent)"
            return "register line: other peripheral (no equivalent)"
    if re.search(r"is unavailable: no equivalent register", m):
        return "register line: UART " + re.search(r"'(\w+)' is unav", m).group(1) if "USART" in m else "register line: I2C CR1 (no equivalent)"
    if re.search(r"undeclared identifier '(RCC_APB\w+ENR_\w+)'", m): return "register line: RCC enable bit"
    if re.search(r"undeclared identifier '(CAN_|SDADC|DAC2|TIM19|GPIO_AF\d_(CAN|TIM19))", m) or re.search(r"unknown type name '(CAN|SDADC|SD)_", m) or "HAL_CAN" in m or "RCC_SDADC" in m or "RCC_TIM19" in m: return "no equivalent: CAN, SDADC, DAC2, TIM19"
    if re.search(r"undeclared identifier '(GPIO_CR|GPIO_CRH|GPIO_CRL)", m): return "register line: GPIO CRL/CRH (pin mode setup, no equivalent)"
    if re.search(r"undeclared identifier '(TIM_|FLASH_|SPI_|DMA_|LPTIM_|I2C_|USART_|FR_NO_EQUIV)", m): return "macro of a register line"
    if re.search(r"member reference base type 'uint32_t'|SD_TypeDef|SDIO", m) or "hsd" in text: return "no equivalent: SDIO"
    if "implicit declaration of function" in m or "undeclared identifier" in m or "unknown type name" in m:
        return "name the layer lacks"
    return "other"


def coarse(c, e):
    m = e["msg"]
    if re.search(r"HRTIM|hrtim", m) or c == "no equivalent: HRTIM": return "K13 HRTIM (no such block)"
    if re.search(r"CAN_TypeDef|'CAN_INSTANCE'|in 'CAN_TypeDef'", m) and re.search(r"redefinition|address of an rvalue|member reference type|CAN_INSTANCE|baudrate|interrupt|expected", m): return "K6 name collision with the layer (BSP_LED_Init, putc, CAN_TypeDef, vApplicationStackOverflowHook)"
    if c == "no equivalent: CAN" or "CAN_IER" in m: return "K1 bxCAN, SDADC, DAC2, TIM19: no such block on these boards"
    if re.search(r"unknown type name '(gpio|spi|dma|dma_channel)_type'", m): return "K16 another vendor's code in the project folder (AT32 headers)"
    if re.search(r"array initializer must be", m): return "K15 other (a -D define the project's build passes)"
    if re.search(r"HAL_TIM_Encoder_|HAL_ADCEx_Injected|LPTIM_HandleTypeDef", m): return "K0 calls added to the layer after the saved run (encoder mode, injected ADC)"
    if c == "middleware header not in repository": return "K2 middleware headers not in the repository (USB device, USB PD, FreeRTOS)"
    if c.startswith("third-party"): return "K3 third-party or toolchain headers not in the repository"
    if c.startswith("project bug"): return "K4 project bug: NULL passed as an integer (ST's GCC 14 rejects it too)"
    if c.startswith("C library"): return "K5 C library name used without its header"
    if c.startswith("name collision"): return "K6 name collision with the layer (BSP_LED_Init, putc, CAN_TypeDef, vApplicationStackOverflowHook)"
    if c == "no equivalent: CAN, SDADC, DAC2, TIM19": return "K1 bxCAN, SDADC, DAC2, TIM19: no such block on these boards"
    if "RCC enable bit" in c: return "K8b register line: RCC enable bit (f103can, already suggested where certain)"
    if "GPIO BSRR/BRR/ODR/IDR" in c: return "K8 GPIO set, reset, write or read register line the rewrite refuses (macro, whole-port write, 32-bit variable)"
    if "GPIO" in c and "no equivalent" in c: return "K9 GPIO pin-mode register line (CRL, CRH, OTYPER)"
    if c.startswith("register line: timer") or (c == "macro of a register line" and re.search(r"TIM_", m)): return "K10 timer register line (SR, CR1, DIER, EGR, PSC, RCR, CCER, BDTR, no handle)"
    if "flash" in c or (c == "macro of a register line" and "FLASH_" in m) or "IWDG" in m or "'int' is not a pointer" in m: return "K11 flash controller and watchdog register line"
    if c.startswith("register line") or c == "macro of a register line" or c.startswith("no equivalent: SDIO"): return "K12 other peripheral register line (EXTI, LPTIM, DMA channel, SPI, I2C, UART, PWR, SDIO)"
    if c.startswith("LL or HAL struct"): return "K7 LL struct field the layer lacks (LL_EXTI_InitTypeDef.Line_64_95)"
    if c == "name the layer lacks" or c == "other":
        return "K14 name the layer lacks (or a non-ST header type)"
    return "K15 other"


def main():
    rep, projs = sys.argv[1], json.load(open(sys.argv[2]))
    per = {}
    for n in NAMES:
        d = json.load(open(f"{rep}/{n}/port-report.json"))
        repl = {(r["file"], r["line"]) for r in (d["suggested"] or {}).get("replacements", [])}
        cls = collections.defaultdict(set)      # class -> {(file,line)}
        names = collections.defaultdict(set)
        for e in d["errors"]:
            if (e["file"], e["line"]) in repl: continue
            text = src(projs[n], e["file"], e["line"])
            c = classify(e, text)
            cls[c].add((e["file"], e["line"]))
            r = re.search(r"'([^']+)'", e["msg"])
            if c == "name the layer lacks" and r: names[r.group(1)].add(n)
        # a line with errors of two classes counts under the first class listed in priority order
        seen = {}
        for c in sorted(cls, key=lambda c: (c.startswith("macro of"), c.startswith("other"))):
            for l in list(cls[c]):
                if l in seen: cls[c].discard(l)
                else: seen[l] = c
        per[n] = {c: v for c, v in cls.items() if v}
    return per


def table(rep, projs):
    """{project: {coarse class: {(file, line)}}} for the lines left after the suggested patch."""
    out = {}
    for n in NAMES:
        d = json.load(open(f"{rep}/{n}/port-report.json"))
        repl = {(r["file"], r["line"]) for r in (d["suggested"] or {}).get("replacements", [])}
        cls, seen = collections.defaultdict(set), set()
        errs = [e for e in d["errors"] if (e["file"], e["line"]) not in repl]
        pri = lambda e: (classify(e, src(projs[n], e["file"], e["line"])) in ("macro of a register line", "other"))
        for e in sorted(errs, key=pri):
            k = (e["file"], e["line"])
            if k in seen: continue
            seen.add(k)
            cls[coarse(classify(e, src(projs[n], e["file"], e["line"])), e)].add(k)
        out[n] = dict(cls)
    return out


def markdown(t):
    cl = collections.defaultdict(lambda: [set(), 0])
    for n, cs in t.items():
        for c, v in cs.items(): cl[c][0].add(n); cl[c][1] += len(v)
    order = sorted(cl, key=lambda c: (-len(cl[c][0]), -cl[c][1], c))
    stuck = [n for n in NAMES if t[n]]
    def reach(closed): return sorted(n for n in stuck if set(t[n]) <= closed)
    L = ["| Rank | Cause class | Projects | Distinct lines | Projects that reach every file compiles if this class alone is closed | Closed with the classes above it too |", "|---|---|---|---|---|---|"]
    acc = set()
    for k, c in enumerate(order, 1):
        acc.add(c)
        L.append(f"| {k} | {c} | {len(cl[c][0])} ({', '.join(sorted(cl[c][0]))}) | {cl[c][1]} | {len(reach({c}))}" + (f" ({', '.join(reach({c}))})" if reach({c}) else "") + f" | {len(reach(acc))}" + (f" ({', '.join(reach(acc))})" if reach(acc) else "") + " |")
    L += ["", "| Project | Lines left | Classes (lines) |", "|---|---|---|"]
    for n in NAMES:
        L.append(f"| {n} | {sum(len(v) for v in t[n].values())} | " + "; ".join(f"{c.split(' ')[0]} ({len(v)})" for c, v in sorted(t[n].items())) + " |")
    return L, order, cl


if __name__ == "__main__":
    t = table(sys.argv[1], json.load(open(sys.argv[2])))
    L, order, cl = markdown(t)
    print("\n".join(L))
