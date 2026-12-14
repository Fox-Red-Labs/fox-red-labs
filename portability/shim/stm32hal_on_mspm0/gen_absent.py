#!/usr/bin/env python3
"""Writes stm32_hal_absent.h and stm32_hal_absent.c: the handle types, configuration structures, instance names, constants and calls of the
ST HAL modules this layer has no driver for (Ethernet, USB device and host, QSPI and OCTOSPI, SAI, SD and MMC cards, external memory controllers,
LTDC, DMA2D, DSI, DCMI, JPEG, crypto, RNG, CEC, SPDIF, HRTIM, DFSDM, FDCAN, I2S, IrDA, SmartCard, synchronous USART, TSC, LCD, comparators and the like), so a
program that carries them still compiles. Names, field lists and prototypes are read from ST's driver headers (a scratch clone, never kept here).

What a call does here: a callback or MspInit is a weak empty function; a call that returns HAL_StatusTypeDef returns HAL_ERROR (the chip has no
block behind it: the program sees the failure at run time, the same way ST's code sees a busy or absent peripheral); a call that returns a state or
a value returns 0. A call the layer implements itself (any name that appears in the layer's own sources or in a `hand:` file) is left out.

  python3 gen_absent.py <ST driver Inc folder>... [dev:<CMSIS device Include folder>]... [hand:<file>]...  (writes next to this script)
"""
import glob, os, re, sys

HERE = os.path.dirname(os.path.abspath(__file__))
read = lambda p: open(p, errors="replace").read()
strip = lambda t: re.sub(r"(?m)^\s*#[^\n]*", " ", re.sub(r"//[^\n]*", " ", re.sub(r"/\*.*?\*/", " ", t, flags=re.S)))

# modules the layer owns (a driver or a no-effect form is written by hand) or another batch owns (RCC and PWR: the clock work)
OWNED = {"def", "hal", "gpio", "gpio_ex", "rcc", "rcc_ex", "pwr", "pwr_ex", "cortex", "exti", "dma", "dma_ex", "uart", "uart_ex", "spi", "spi_ex", "i2c", "i2c_ex",
         "tim", "tim_ex", "adc", "adc_ex", "flash", "flash_ex", "flash_ramfunc", "iwdg", "wwdg", "crc", "crc_ex", "rtc", "rtc_ex", "dac", "dac_ex", "conf", "legacy",
         "smbus", "smbus_ex", "can", "gpio_ex_", "mdma", "icache", "dcache", "gtzc", "ramecc", "pka", "otfdec", "ucpd", "pssi", "mdios", "gfxmmu", "sdadc", "crs",
         "cordic", "fmac", "ltdc_ex_", "tamp", "rtc_ex_"}
# Modules a target implements itself (a hand-written header and source for that target only). Its types and calls here are wrapped in `#ifndef FR_OWNS_<MODULE>`;
# stm32_hal_mspm0.h defines the macro for that target before including stm32_hal_absent.h, so the target has one definition and every other target still has the absent form.
GUARDED = {"lcd": "FR_OWNS_LCD", "cryp": "FR_OWNS_CRYP", "rng": "FR_OWNS_RNG", "hash": "FR_OWNS_HASH", "pcd": "FR_OWNS_PCD"}
def guard_of(name):
    tk = [x for x in name.split("_") if x]
    if tk and tk[0] in ("HAL", "LL") and len(tk) > 1: tk = tk[1:]
    if not tk: return None
    w = tk[0].lower()
    for k, g in GUARDED.items():
        if w.startswith(k): return g      # CRYPEx belongs to CRYP
    return None
def wrapped(name, text):
    g = guard_of(name)
    return f"#ifndef {g}\n{text}\n#endif" if g else text
HAND_FILES = ["stm32_hal_mspm0.h", "stm32_hal_compat.h", "stm32_ll_mspm0.h", "stm32_hal_types.h", "stm32_hal_mspm0.c", "stm32_hal_compat.c", "stm32_hal_extra.c",
              "stm32_ll_mspm0.c", "stm32_hal_unicomm.inc", "stm32_hal_more.h", "stm32_hal_more.c",
              "stm32_hal_cortex.h", "stm32_hal_cortex.c", "stm32_hal_eth.h", "stm32_hal_rcc.h", "stm32_hal_rcc_gen.h", "stm32_hal_rcc.inc"]
args = sys.argv[1:]
incs = [a for a in args if ":" not in a]
devs = [a[4:] for a in args if a.startswith("dev:")]
hand = HAND_FILES + [a[5:] for a in args if a.startswith("hand:")]
layer_txt = " ".join(strip(read(os.path.join(HERE, f))) for f in hand if os.path.exists(os.path.join(HERE, f)) or os.path.exists(f))
layer_txt += " ".join(strip(read(f)) for f in hand if os.path.isabs(f) and os.path.exists(f))
owned_words = set(re.findall(r"[A-Za-z_]\w*", layer_txt))
# stm32_hal_eth.h (gen_eth.py) declares the Ethernet calls and has no body for them: a call it declares still gets its failing body here.
DECL_ONLY = ["stm32_hal_eth.h"]
owned_calls = set(re.findall(r"[A-Za-z_]\w*", " ".join(strip(read(os.path.join(HERE, f))) for f in hand if f not in DECL_ONLY and os.path.exists(os.path.join(HERE, f)))))
for f in hand:     # a name the layer defines as a macro (HAL_xxx_GetState(h)) is the layer's too
    pth = f if os.path.isabs(f) else os.path.join(HERE, f)
    if os.path.exists(pth):
        owned_words |= set(re.findall(r"(?m)^\s*#\s*define\s+([A-Za-z_]\w*)", read(pth)))
        if f not in DECL_ONLY: owned_calls |= set(re.findall(r"(?m)^\s*#\s*define\s+([A-Za-z_]\w*)", read(pth)))

BASIC = {"uint8_t", "uint16_t", "uint32_t", "int8_t", "int16_t", "int32_t", "uint64_t", "int64_t", "int", "void", "float", "double", "FunctionalState", "FlagStatus",
         "ITStatus", "ErrorStatus", "IRQn_Type", "size_t", "char", "unsigned", "long", "short", "uintptr_t", "HAL_StatusTypeDef", "HAL_LockTypeDef", "GPIO_TypeDef",
         "DMA_HandleTypeDef", "GPIO_InitTypeDef", "DMA_InitTypeDef", "UART_HandleTypeDef", "SPI_HandleTypeDef", "I2C_HandleTypeDef", "TIM_HandleTypeDef",
         "ADC_HandleTypeDef", "DMA_Channel_TypeDef", "USART_TypeDef", "TIM_TypeDef", "I2C_TypeDef", "SPI_TypeDef", "ADC_TypeDef", "RTC_HandleTypeDef"}

LL_MODULES = ("usb", "fmc", "fsmc", "sdmmc", "delayblock", "ucpd")      # ST's low-layer headers whose structures and constants the HAL handles of absent modules use
def stems(inc):
    for path in sorted(glob.glob(os.path.join(inc, "stm32*xx_hal_*.h")) + [p for m in LL_MODULES for p in glob.glob(os.path.join(inc, f"stm32*xx_ll_{m}.h"))]):
        st = re.sub(r"^stm32[a-z0-9]{2,4}xx_", "", os.path.basename(path))[:-2]
        if st.startswith("hal_"): yield st[4:], path
        elif st.startswith("ll_"): yield st, path

# array sizes in handle structures name constants (ETH_TX_DESC_CNT): resolve them to ST's numbers
numdef = {}
for inc in incs:
    for st, path in stems(inc):
        for m in re.finditer(r"(?m)^\s*#\s*define\s+([A-Z][A-Z0-9_]*)\s+\(?(\d+)U?\)?\s*(?:/\*.*)?$", read(path)): numdef.setdefault(m.group(1), int(m.group(2)))
def dim(arr):
    if not arr: return ""
    e = re.sub(r"(\d+)[uU]\b", r"\1", arr[1:-1]); e = re.sub(r"[A-Za-z_]\w*", lambda m: str(numdef.get(m.group(0), 1)), e)
    try: v = int(eval(e, {"__builtins__": {}}, {}))
    except Exception: v = 1
    return f"[{max(v, 1)}]"
INST_DENY = {"DBG"}      # a common word: a library names its own logging function DBG (lbthomsen/stm32-w25qxx), so the macro would break a file that compiles without it
# ---- structures, handle types and enumerations ----
structs, enums, handles = {}, {}, {}        # name -> {"tag", "fields"}
def fields_of(body):
    out = []
    for decl in body.split(";"):
        decl = re.sub(r"\s+", " ", decl).strip()
        if not decl or "(" in decl or "{" in decl: continue
        decl = re.sub(r"\b__IO\b|\b__I\b|\b__O\b|\b__RW\b", "volatile", decl)
        mm = re.match(r"^((?:volatile |const |struct |unsigned |enum )*[A-Za-z_]\w*(?: \*)?) ?(.+)$", decl)
        if not mm: continue
        ct, names = mm.group(1).strip(), mm.group(2)
        for part in names.split(","):
            pm = re.match(r"^\s*(\*?)\s*([A-Za-z_]\w*)\s*(\[[^\]]*\])?(?:\s*:\s*\d+)?$", part)
            if pm: out.append((ct + (" *" if pm.group(1) else ""), pm.group(2), pm.group(3) or ""))
    return out
# The calls stm32_hal_eth.h declares keep its exact signatures: their failing bodies are written from those lines, and no second prototype is written.
eth_decl = {}
_ep = os.path.join(HERE, "stm32_hal_eth.h")
if os.path.exists(_ep):
    for m in re.finditer(r"(?m)^\s*([A-Za-z_][\w \*]*?)\s+\**\s*(HAL\w+)\s*\(([^;{}]*?)\)\s*;", strip(read(_ep))):
        eth_decl[m.group(2)] = (re.sub(r"\s+", " ", m.group(1)).strip(), re.sub(r"\s+", " ", m.group(3)).strip())
for inc in incs:
    for st, path in stems(inc):
        if st in OWNED: continue
        t = strip(read(path))
        for m in re.finditer(r"typedef\s+struct\s*(\w*)\s*\{([^{}]*(?:\{[^{}]*\}[^{}]*)*)\}\s*(\w+)\s*;", t):
            tag, body, name = m.groups()
            if name.endswith("_TypeDef") and not name.endswith(("InitTypeDef", "ConfTypeDef", "ConfigTypeDef", "CmdTypeDef", "ParamTypeDef", "HandleTypeDef", "StatusTypeDef")): continue   # register blocks come from the CMSIS headers
            tgt = handles if name.endswith("_HandleTypeDef") else structs
            e = tgt.setdefault(name, {"tag": tag, "fields": []})
            have = {f[1] for f in e["fields"]}
            for f in fields_of(body):
                if f[1] not in have: have.add(f[1]); e["fields"].append(f)
        for m in re.finditer(r"typedef\s+enum\s*\w*\s*\{([^{}]*)\}\s*(\w+)\s*;", t):
            for mem in re.findall(r"(?:^|,)\s*([A-Z][A-Za-z0-9_]+)\s*(?:=|,|$)", m.group(1)): enums[mem] = 1
            enums.setdefault("@" + m.group(2), 1)

known = set(BASIC)
def base_of(ct): return re.sub(r"\b(volatile|const|struct|unsigned|enum)\b|\*", "", ct).strip()
def emit_order(names):
    done, order = set(), []
    def go(n):
        if n in done or owned_name(n): return
        done.add(n)
        e = structs.get(n) or handles.get(n)
        for ct, fn, arr in e["fields"]:
            b = base_of(ct)
            if (b in structs or b in handles) and b != n and "*" not in ct: go(b)
        order.append(n)
    for n in names: go(n)
    return order
def owned_name(n): return n in owned_words
enum_types = {k[1:] for k in enums if k.startswith("@")}
fnptr = set()
for inc in incs:
    for st, path in stems(inc):
        fnptr |= set(re.findall(r"typedef\s+[\w ]+\(\s*\*\s*(\w+)\s*\)\s*\(", strip(read(path))))
BASIC_PTR = fnptr
def ctype(ct):
    b = base_of(ct)
    if b in BASIC or b in structs or b in handles: return ct
    if b in enum_types: return "uint32_t" if "*" not in ct else "uint32_t *"
    return "void *" if "*" in ct else "uint32_t"

O = ["/* generated by gen_absent.py from the field lists, constants and prototypes of ST's driver headers (union over families). Do not edit; rerun the script.",
     "   The ST modules this layer has no driver for: types and names so the program compiles, calls that fail (see stm32_hal_absent.c). */",
     "#ifndef STM32_HAL_ABSENT_H", "#define STM32_HAL_ABSENT_H", ""]
# the layer's own typedef targets (a name it already defines is skipped)
for n in list(structs) + list(handles):
    pass
want = [n for n in list(structs) + list(handles) if not owned_name(n)]
for n in sorted(enum_types):
    if not owned_name(n): O.append(wrapped(n, f"typedef uint32_t {n};"))
# register-block types and their instance names from the CMSIS device headers
inst_types, inst = set(), {}
for d in devs:
    for p in sorted(glob.glob(os.path.join(d, "stm32*.h"))):
        for m in re.finditer(r"^\s*#\s*define\s+(\w+)\s+\(\(\s*(\w+TypeDef)\s*\*\s*\)\s*\w+\s*\)", read(p), flags=re.M):
            pre = re.sub(r"\d+$", "", re.sub(r"_?TypeDef$", "", m.group(2)))
            if m.group(1) in INST_DENY or not m.group(1).startswith(pre.split("_")[0]): continue     # DBG for DBGMCU_TypeDef is a common word a program may use for its own function
            if not owned_name(m.group(1)) and not owned_name(m.group(2)):
                inst_types.add(m.group(2)); inst.setdefault(m.group(1), m.group(2))
for n in sorted(handles):    # a handle's Instance type may be a register block no instance names: make sure it exists
    for ct, fn, arr in handles[n]["fields"]:
        b = base_of(ct)
        if b.endswith("_TypeDef") and b not in BASIC and b not in structs and b not in handles and not owned_name(b): inst_types.add(b)
for t in sorted(inst_types): O.append(wrapped(t, f"typedef struct {{ uint32_t unused; }} {t};"))
for n in emit_order([n for n in want if n in structs or n in handles]):
    e = structs.get(n) or handles[n]
    fl = " ".join(f"{ctype(ct) if base_of(ct) not in inst_types else ct} {fn}{dim(arr)};" for ct, fn, arr in e["fields"]) or "uint32_t unused;"
    tag = e["tag"] or ("__" + n if n in handles else "")
    O.append(wrapped(n, f"typedef struct {tag} {{ {fl} }} {n};"))
# a handle may name its own tag in a field (struct __X_HandleTypeDef *hx): forward declare the tags
fw = sorted({(structs.get(n) or handles[n])["tag"] or ("__" + n) for n in want if n in handles})
O.insert(O.index("") + 1, "".join(f"struct {t};\n" for t in fw))
for i, (n, t) in enumerate(sorted(inst.items())):
    O.append(wrapped(t, f"#ifndef {n}\n#define {n} (({t} *)(0x40000000u + {i * 0x400}u))\n#endif"))      # an instance of a module the target owns (LCD on the L2228) is wrapped like its type: the absent address must not replace DriverLib's LCD
O.append("")

# ---- constants: every #define NAME value and enumeration member of the modules above ----
consts = {}
for inc in incs:
    for st, path in stems(inc):
        if st in OWNED: continue
        for m in re.finditer(r"(?m)^\s*#\s*define\s+([A-Z][A-Z0-9_]*)\s+\S", read(path)):
            n = m.group(1)
            if n.endswith("_H") or n.startswith(("IS_", "USE_", "STM32")) or n.endswith("_MODULE_ENABLED") or n.endswith(("_VERSION", "_VERSION_MAIN")): continue
            consts[n] = 1
for k in enums:
    if not k.startswith("@"): consts[k] = 1
for n in list(consts):
    if owned_name(n): del consts[n]
SIZED = re.compile(r"(_CNT|_COUNT|_NBR|_NUMBER|_SIZE|_LENGTH|_LEN|_MAX)$")      # programs size arrays and loops with these: a small number, not a made-up big one
for i, n in enumerate(sorted(consts)):
    O.append(wrapped(n, f"#ifndef {n}\n#define {n} (" + ("4u" if SIZED.search(n) else f"0x{0x20000 + i:X}u") + ")\n#endif"))      # constants of a module the target owns are its own (HAL_LCD_STATE_READY on the L2228)
O.append("")

# ---- prototypes ----
protos = {}
RET = r"(?:HAL_StatusTypeDef|void|uint32_t|uint16_t|uint8_t|int32_t|int|HAL_\w+TypeDef|\w+StateTypeDef|FlagStatus|FunctionalState|float|uint64_t|\w+_TypeDef\s*\*)"
for inc in incs:
    for st, path in stems(inc):
        if st in OWNED: continue
        t = strip(read(path))
        for m in re.finditer(r"(?m)^\s*(" + RET + r")\s+(HAL\w+)\s*\(([^;{}]*?)\)\s*;", t):
            ret, name, params = re.sub(r"\s+", " ", m.group(1)).strip(), m.group(2), re.sub(r"\s+", " ", m.group(3)).strip()
            if name in protos or name in owned_calls: continue
            if name in eth_decl:
                protos[name] = ("__eth__", []); continue
            ps, ok = [], True
            for k, p in enumerate([x.strip() for x in params.split(",")] if params and params != "void" else []):
                if "(" in p or "..." in p: ok = False; break
                mm = re.match(r"^((?:const |volatile |struct |unsigned |enum )*[A-Za-z_]\w*)\s*((?:\*\s*)*)(?:(\w+))?\s*(\[[^\]]*\])?$", p)
                if not mm: ok = False; break
                base, stars, pname, arr = mm.groups()
                core = base_of(base)
                if core in enum_types and not owned_name(core): core_ok = True
                elif core in BASIC or core in structs or core in handles or core in inst_types or core in enum_types: core_ok = True
                else: core_ok = False
                if core in fnptr: base, stars, arr, core_ok = "void", "*", "", True
                if not core_ok:
                    base = "void" if stars or arr else "uint32_t"; stars = stars or ("*" if arr else ""); arr = ""
                ps.append(f"{base} {stars}p{k}{arr or ''}".replace("  ", " "))
            if not ok: continue
            rb = ret
            if rb.endswith("*"): rb = "void *"
            elif rb not in BASIC and rb != "HAL_StatusTypeDef": rb = "uint32_t"
            protos[name] = (rb, ps)
C = ["/* generated by gen_absent.py. Do not edit; rerun the script. Each call sits in its own section so the linker drops the ones a program does not call. */", '#include "stm32_hal_mspm0.h"', ""]
for name, (r, ps) in sorted(protos.items()):
    if r == "__eth__":
        er, eps = eth_decl[name]
        star = "*" if re.search(r"\*\s*" + name + r"\s*\(", strip(read(_ep))) else ""
        er = er + (" *" if star and not er.endswith("*") else "")
        names = [re.findall(r"\w+", p)[-1] for p in eps.split(",")] if eps not in ("", "void") else []
        use = "".join(f"(void){n}; " for n in names)
        weak = bool(re.search(r"Callback$|Msp(De)?Init$|MspPostInit$|Cplt\w*Callback$", name))
        body = "" if er == "void" else ("return HAL_OK;" if weak and er == "HAL_StatusTypeDef" else "return HAL_ERROR;" if er == "HAL_StatusTypeDef" else ("return (void *)0;" if er.endswith("*") else "return 0;"))
        C.append(("__weak " if weak else "") + f'__attribute__((section(".text.fr_abs_{name}"))) {er} {name}({eps}) {{ ' + use + body + " }")
        continue
    sig = f"{r} {name}({', '.join(ps) if ps else 'void'})"
    O.append(wrapped(name, sig + ";"))
    use = "".join(f"(void)p{k}; " for k in range(len(ps)))
    weak = bool(re.search(r"Callback$|Msp(De)?Init$|MspPostInit$|Cplt\w*Callback$", name))
    if weak: body = "" if r == "void" else ("return HAL_OK;" if r == "HAL_StatusTypeDef" else "return 0;")
    else: body = "" if r == "void" else ("return HAL_ERROR;" if r == "HAL_StatusTypeDef" else ("return (void *)0;" if r.endswith("*") else "return 0;"))
    C.append(wrapped(name, ("__weak " if weak else "") + f'__attribute__((section(".text.fr_abs_{name}"))) ' + sig + " { " + use + body + " }"))
O += ["", "#endif", ""]
open(os.path.join(HERE, "stm32_hal_absent.h"), "w").write("\n".join(O))
open(os.path.join(HERE, "stm32_hal_absent.c"), "w").write("\n".join(C) + "\n")
print(len(want), "types,", len(inst), "instance names,", len(consts), "constants,", len(protos), "calls", file=sys.stderr)
