#!/usr/bin/env python3
"""ioc2ti.py: STM32CubeMX .ioc project -> TI SysConfig script, st_pinmap.h and a human report.

    python3 ioc2ti.py project.ioc --board mspm0g3507 --out outdir [--name proj]

Writes outdir/<name>.syscfg, outdir/st_pinmap.h, outdir/<name>.report.md and outdir/<name>.map.json.
The pin-function table behind it is afdb/<board>.json (gen_afdb.py builds it from TI's SysConfig device data).
Method, limits and numbers: README.md in this folder."""
import argparse, collections, itertools, json, math, os, re, sys

HERE = os.path.dirname(os.path.abspath(__file__))

# ---------------------------------------------------------------- .ioc parsing
def unescape(s):
    return re.sub(r"\\(.)", r"\1", s)

def parse_props(path):
    props = {}
    for line in open(path, encoding="utf-8", errors="replace"):
        line = line.rstrip("\r\n")
        if not line or line[0] in "#!":
            continue
        m = re.match(r"((?:\\.|[^=\\])*)=(.*)$", line)
        if not m:
            continue
        props[unescape(m.group(1))] = unescape(m.group(2))
    return props

PIN_KEY = re.compile(r"^(P[A-K]\d+)(?:[ \-].*?)?\.(\w+)$")

class Ioc:
    def __init__(self, path):
        self.path = path
        self.props = parse_props(path)
        p = self.props
        self.mcu = p.get("Mcu.UserName") or p.get("Mcu.Name") or "?"
        self.family = p.get("Mcu.Family", "?")
        self.pins = collections.OrderedDict()      # 'PA5' -> {attr: value}
        self.ip = collections.defaultdict(dict)    # 'TIM3' -> {param: value}
        for k, v in p.items():
            m = PIN_KEY.match(k)
            if m:
                self.pins.setdefault(m.group(1), {})[m.group(2)] = v
                continue
            head, _, rest = k.partition(".")
            if rest and not head.startswith(("VP_", "Mcu", "NVIC", "ProjectManager", "PCC", "File", "board", "CAD", "Dma", "SH")):
                self.ip[head][rest] = v

    def sysclk(self):
        for key in ("RCC.SYSCLKFreq_VALUE", "RCC.HCLKFreq_Value"):
            if key in self.props:
                try:
                    return float(self.props[key])
                except ValueError:
                    pass
        return None

# ---------------------------------------------------------------- what an ST signal asks for
UNSUP = [  # regex on the ST signal -> (code, reason, what takes over)
    (r"^FMC_|^FSMC_", ("fmc", "no external memory bus on the MSPM0", "an SPI memory driven by the SPI layer; the layer answers FMC calls with HAL_ERROR")),
    (r"^LTDC_", ("ltdc", "no LCD-TFT controller", "SPI or I2C display drivers; the L2228 has a segment LCD block only")),
    (r"^ETH_", ("eth", "no Ethernet MAC", "none on these chips; the AM243x layer covers Ethernet")),
    (r"^USB_|^USB_OTG", ("usb", "USB device exists only on the G5187 and the MSPM33; no OTG, no ST USB stack on this layer", "G5187 USB full-speed device (TinyUSB port)")),
    (r"^UCPD\d|^UCPD_", ("ucpd", "no USB power-delivery PHY", "external PD controller on I2C")),
    (r"^CEC$", ("cec", "no HDMI-CEC block", "a GPIO and a timer in software")),
    (r"^LPTIM\d?_", ("lptim", "no LPTIM block; the layer returns HAL_ERROR for LPTIM", "a TIMG timer in periodic or capture mode on the pin shown in the table")),
    (r"^COMP\d?_|^COMP_DAC|^SharedAnalog", ("comp", "ST comparator pin or shared analog pin: no ST pin function to carry over", "TI COMP module on a pin with a COMP input (see the board table)")),
    (r"^RTC_", ("rtc", "RTC time-stamp and tamper pins have no equivalent function pin", "a GPIO with interrupt (EXTI) on the chosen pin")),
    (r"^I2S", ("i2s", "ST I2S pin; the layer has no I2S", "G5187 and MSPM33 have an I2S block (I2S0); other chips use SPI plus a codec driver")),
    (r"^SAI\d", ("sai", "no SAI block", "I2S0 on the G5187 or MSPM33")),
    (r"^SDMMC|^SDIO", ("sdmmc", "no SD host controller", "an SD card in SPI mode")),
    (r"^DCMI_", ("dcmi", "no camera interface", "none")),
    (r"^QUADSPI|^OCTOSPI|^OSPI", ("qspi", "no memory-mapped quad SPI on the MSPM0 (the MSPM33 has QSPI)", "SPI flash through the SPI layer")),
    (r"^FDCAN\d?_|^CAN\d?_", ("can", "the layer has no CAN; only some TI parts carry a CAN-FD block", "MCAN module on the pin shown in the table")),
    (r"^DAC\d?_OUT|^DAC_OUT", ("dac", "ST DAC pin; the layer's DAC calls are accepted only on the G3507 (DAC0)", "DAC0 output pin shown in the table")),
    (r"^OPAMP|^OPA", ("opamp", "ST op-amp pin; TI op-amp module exists on some parts", "TI OPA/GPAMP module")),
    (r"^RCC_MCO|^RCC_LSCO", ("mco", "clock output pin", "SYSCTL clock-out pin shown in the table")),
    (r"^IR_|^SWPMI|^SPDIFRX|^DFSDM|^HRTIM|^JPEG|^CRS|^TSC_|^LCD_|^LPGPIO|^DSI|^GFXMMU", ("other", "peripheral with no counterpart in the chip family", "none")),
    (r"^UART\d?_(DE|RE)|^USART\d_(DE|CK)|^LPUART\d_DE", ("rs485-ck", "UART clock or driver-enable pin (synchronous or RS-485 hardware control)", "RTS pin of the same UART for RS-485; no UART clock output")),
]
CLOCK_RE = re.compile(r"^RCC_(OSC|OSC32)(_IN|_OUT)$|^RCC_OSC\d*_(IN|OUT)$")
DEBUG_RE = re.compile(r"^(SYS|DEBUG)_(J|SW|TRACE)|^SYS_JT|^SYS_SW|^SYS_TRACE|^DEBUG_")
SKIP_RE = re.compile(r"^(SYS_WKUP|PWR_WKUP|SYS_VS|RCC_)")  # wake-up pins are a GPIO with interrupt

class Req:
    """One thing the ST project wants. kind: gpio | group | unsupported | handled."""
    def __init__(self, kind, **kw):
        self.kind = kind
        self.__dict__.update(kw)

def extract(ioc):
    groups = collections.OrderedDict()   # (kind, st instance) -> Req(kind='group')
    gpios, unsup, handled = [], [], []
    for pin, a in ioc.pins.items():
        sig = a.get("Signal", "")
        label = a.get("GPIO_Label", "")
        if not sig:
            continue
        item = dict(st_pin=pin, signal=sig, label=label, attrs=a)
        m = None
        if sig in ("GPIO_Output", "GPIO_Input", "GPIO_Analog", "EVENTOUT") or re.fullmatch(r"GPXTI\d+", sig):
            kind = "out" if sig == "GPIO_Output" else ("exti" if sig.startswith("GPXTI") else "in")
            if sig == "GPIO_Analog":
                kind = "analog"
            if sig == "EVENTOUT":
                unsup.append(dict(item, code="eventout", reason="cortex EVENTOUT pin: no event-out function", alt="a GPIO output"))
                continue
            gpios.append(dict(item, gkind=kind))
            continue
        if CLOCK_RE.match(sig):
            handled.append(dict(item, why="crystal pin: the clock tree is set by SYSCTL; no pin is used", where="clock"))
            continue
        if DEBUG_RE.match(sig):
            handled.append(dict(item, why="debug pin: the LaunchPad kit's XDS110 probe owns SWD", where="debug"))
            continue
        if re.match(r"^(SYS_WKUP|PWR_WKUP)", sig):
            gpios.append(dict(item, gkind="exti", note="wake-up pin becomes a GPIO interrupt"))
            continue
        m = re.fullmatch(r"(?:S_)?(?:TIM)(\d+)_(CH\d)(N?)(?:_ETR)?", sig) or re.fullmatch(r"(?:S_)?(?:TIM)(\d+)_(CH\d)(N)", sig)
        if m:
            if m.group(3):
                unsup.append(dict(item, code="tim-complementary", reason=f"TIM{m.group(1)} complementary output {m.group(2)}N", alt="a TIMA CCPn_CMPL pin (TIMA instances only; see the board table)"))
                continue
            g = groups.setdefault(("tim", "TIM" + m.group(1)), Req("group", gkind="tim", st="TIM" + m.group(1), roles={}))
            g.roles[m.group(2)] = item
            continue
        if re.fullmatch(r"(?:S_)?TIM\d+_(ETR|BKIN\d?|CH\d_ETR|ETR_\w+)", sig):
            unsup.append(dict(item, code="tim-trigger", reason="timer external trigger or break input", alt="a GPIO interrupt on the chosen pin; TIMA FAULT inputs for break"))
            continue
        m = re.fullmatch(r"(USART|UART|LPUART)(\d+)_(TX|RX|CTS|RTS|CK|DE)", sig)
        if m:
            role = m.group(3)
            if role in ("CK", "DE"):
                unsup.append(dict(item, code="uart-" + role.lower(), reason=("UART clock output (synchronous mode)" if role == "CK" else "UART driver-enable (RS-485) pin"),
                                  alt=("RTS of the same UART drives an RS-485 transceiver" if role == "DE" else "SPI instead of synchronous USART")))
                continue
            g = groups.setdefault(("uart", m.group(1) + m.group(2)), Req("group", gkind="uart", st=m.group(1) + m.group(2), roles={}))
            g.roles[role] = item
            continue
        m = re.fullmatch(r"I2C(\d+)_(SDA|SCL|SMBA)", sig)
        if m:
            if m.group(2) == "SMBA":
                unsup.append(dict(item, code="i2c-smba", reason="SMBus alert pin", alt="a GPIO interrupt"))
                continue
            g = groups.setdefault(("i2c", "I2C" + m.group(1)), Req("group", gkind="i2c", st="I2C" + m.group(1), roles={}))
            g.roles[m.group(2)] = item
            continue
        m = re.fullmatch(r"SPI(\d+)_(SCK|MOSI|MISO|NSS)", sig)
        if m:
            g = groups.setdefault(("spi", "SPI" + m.group(1)), Req("group", gkind="spi", st="SPI" + m.group(1), roles={}))
            g.roles[m.group(2)] = item
            continue
        m = re.fullmatch(r"ADC(\d?|x)_IN(\d+)", sig) or re.fullmatch(r"ADC(\d?|x)_INP(\d+)", sig)
        if m:
            inst = "ADC" + (m.group(1) if m.group(1) not in ("", "x") else "1")
            g = groups.setdefault(("adc", inst), Req("group", gkind="adc", st=inst, roles={}))
            g.roles["IN" + m.group(2)] = item
            continue
        for rx, (code, reason, alt) in UNSUP:
            if re.search(rx, sig):
                unsup.append(dict(item, code=code, reason=reason, alt=alt))
                break
        else:
            if SKIP_RE.match(sig):
                handled.append(dict(item, why="clock or wake-up pin with no pin function on the TI side", where="clock"))
            else:
                unsup.append(dict(item, code="unknown-signal", reason=f"ST signal {sig} has no known TI counterpart", alt="none known"))
    return list(groups.values()), gpios, unsup, handled

# ---------------------------------------------------------------- board table
def load_board(board):
    p = os.path.join(HERE, "afdb", board + ".json")
    if not os.path.exists(p):
        have = sorted(f[:-5] for f in os.listdir(os.path.join(HERE, "afdb")))
        sys.exit(f"no pin table for {board}; known boards: {', '.join(have)}")
    db = json.load(open(p))
    db["by_fn"] = collections.defaultdict(list)    # (kind, inst, sig) -> [pins]
    for pin, d in db["pins"].items():
        for kind, inst, sig in d["f"]:
            db["by_fn"][(kind, inst, sig)].append(pin)
    db["insts"] = collections.defaultdict(set)
    for (kind, inst, sig) in db["by_fn"]:
        db["insts"][kind].add(inst)
    return db

def pin_cost(db, pin, want=None):
    """Lower is better. want: 'bc' to prefer the probe's serial pins, 'led' or 'button' for a labelled pin."""
    d = db["pins"][pin]
    if d["cls"] == "hard":
        return None
    c = 0 if d["hdr"] else 8
    cls = d["cls"]
    if cls == "bc":
        c += -12 if want == "bc" else 30
    elif cls == "led":
        c += -12 if want == "led" else 14
    elif cls == "button":
        c += -12 if want == "button" else 14
    elif cls == "soft":
        c += 25
    return c

# ---------------------------------------------------------------- candidates per group
ROLE_TI = {"uart": {"TX": "TX", "RX": "RX", "CTS": "CTS", "RTS": "RTS"},
           "i2c": {"SDA": "SDA", "SCL": "SCL"},
           "spi": {"SCK": "SCLK", "MOSI": "PICO", "MISO": "POCI", "NSS": "CS0"}}
OPTIONAL = {"uart": ("CTS", "RTS"), "spi": ("NSS",)}

def st_adc_channel(role):
    return int(role[2:])

def candidates(db, g, want, limit=60):
    """All ways to give one ST group a TI instance and pins, best first. Each: (cost, ti_inst, {role: (pin, ti_signal)})."""
    kind = g.gkind
    out = []
    if kind in ("uart", "i2c", "spi"):
        req = {r: ROLE_TI[kind][r] for r in g.roles if r not in OPTIONAL.get(kind, ())}
        if not req:
            req = {r: ROLE_TI[kind][r] for r in g.roles}
        if kind in ("spi", "i2c"):
            # a TI SPI or I2C block always owns its data pins; SysConfig picks them itself and may collide, so name them
            for r in (("SCK", "MOSI", "MISO") if kind == "spi" else ("SDA", "SCL")):
                req.setdefault(r, ROLE_TI[kind][r])
        for inst in sorted(db["insts"][kind]):
            opts = []
            for r, sig in req.items():
                pins = [(p, pin_cost(db, p, want if (kind == "uart" and want == "bc") else None)) for p in db["by_fn"].get((kind, inst, sig), [])]
                pins = [(p, c) for p, c in pins if c is not None]
                opts.append(pins)
            if any(not o for o in opts):
                continue
            for combo in itertools.product(*opts):
                ps = [p for p, _ in combo]
                if len(set(ps)) < len(ps):
                    continue
                out.append((sum(c for _, c in combo), inst, {r: (p, req[r]) for r, (p, _) in zip(req, combo)}))
    elif kind == "tim":
        for inst in sorted(db["insts"]["tim"]):
            if db["id"] in TIM_ADC_ROUTED and inst in TIM_RESERVED.get(db["id"], ()):
                continue                                                # the layer keeps this chip timer for itself
            ccps = sorted({s for (k, i, s) in db["by_fn"] if k == "tim" and i == inst and not s.endswith("_CMPL")})
            opts = []
            for r in g.roles:
                n = int(r[2:]) - 1
                o = []
                for s in ccps:
                    for p in db["by_fn"][("tim", inst, s)]:
                        c = pin_cost(db, p)
                        if c is not None:
                            o.append((p, s, c + (0 if int(s[3:]) == n else 1)))
                opts.append(o)
            if any(not o for o in opts):
                continue
            for combo in itertools.product(*opts):
                ps = [x[0] for x in combo]
                ss = [x[1] for x in combo]
                if len(set(ps)) < len(ps) or len(set(ss)) < len(ss):
                    continue
                out.append((sum(x[2] for x in combo), inst, {r: (x[0], x[1]) for r, x in zip(g.roles, combo)}))
    elif kind == "adc":
        for inst in sorted(db["insts"]["adc"]):
            # ST channel numbers are not chip channels, so the channels are interchangeable: take the n cheapest distinct pins
            o = {}
            for (k, i, s), pins in db["by_fn"].items():
                if k == "adc" and i == inst:
                    for p in pins:
                        c = pin_cost(db, p)
                        if c is not None and (p not in o or c < o[p][1]):
                            o[p] = (s, c)
            ranked = sorted(o.items(), key=lambda kv: (kv[1][1], kv[0]))
            roles = sorted(g.roles, key=lambda r: int(r[2:]))[:db.get("adc_mem", {}).get(inst, 16)]
            if len(ranked) < len(roles):
                continue
            pick = ranked[:len(roles)]
            out.append((sum(c for _, (_, c) in pick), inst, {r: (p, s) for r, (p, (s, _)) in zip(roles, pick)}))
    out.sort(key=lambda t: (t[0], t[1], sorted(t[2].items())))
    if kind in ("uart", "i2c", "spi") and db["id"] in UNICOMM_ROUTED:
        # the best 60 of all blocks can all be one block's pad combinations (a second UART would then have only the block the first one took): keep the best of every block
        per, keep = collections.Counter(), []
        for c in out:
            if per[c[1]] < UC_PER_INST:
                per[c[1]] += 1
                keep.append(c)
        return keep
    if kind == "tim" and db["id"] in TIM_ADC_ROUTED:
        # the best 60 of all timers can all be one timer's combinations (a busy TIMA0 then leaves the group nothing): keep the best of every chip timer
        per, keep = collections.Counter(), []
        for c in out:
            if per[c[1]] < TIM_PER_INST:
                per[c[1]] += 1
                keep.append(c)
        return keep
    return out[:limit]

def solve(db, groups, wants, reserved=()):
    """Depth-first search with a node budget: every group gets an instance and pins, no pin or instance used twice."""
    cands = [candidates(db, g, wants.get(id(g))) for g in groups]
    # a group with a preference (the console UART) is placed first: the search keeps its best pins while the node budget lasts
    order = sorted(range(len(groups)), key=lambda i: (0 if wants.get(id(groups[i])) else 1, len(cands[i]) or 10 ** 6, i))
    best = {"cost": 10 ** 9, "pick": None}
    nodes = [0]
    SKIP = 400

    def uc_block(inst):
        return inst.split("_")[0] if inst.startswith("UC") else inst

    def rec(k, cost, used_pins, used_insts, pick):
        nodes[0] += 1
        if nodes[0] > 120000 or cost >= best["cost"]:
            return
        if k == len(order):
            best["cost"], best["pick"] = cost, dict(pick)
            return
        gi = order[k]
        for c, inst, roles in cands[gi]:
            pins = {p for p, _ in roles.values()}
            key = (groups[gi].gkind if groups[gi].gkind in ("uart", "i2c", "spi") else groups[gi].gkind, inst)
            ik = uc_block(inst) if inst.startswith("UC") else inst
            if pins & used_pins or (groups[gi].gkind in ("uart", "i2c", "spi", "tim", "adc") and ik in used_insts):
                continue
            pick[gi] = (inst, roles)
            rec(k + 1, cost + c, used_pins | pins, used_insts | {ik}, pick)
            del pick[gi]
        pick[gi] = None
        rec(k + 1, cost + SKIP, used_pins, used_insts, pick)
        del pick[gi]

    rec(0, 0, frozenset(reserved), frozenset(), {})
    return best["pick"] or {}, nodes[0]

# ---------------------------------------------------------------- parameter translation
def num(s, default=None):
    try:
        return int(str(s), 0)
    except (TypeError, ValueError):
        try:
            return float(s)
        except (TypeError, ValueError):
            return default

def uart_params(ioc, g):
    p = ioc.ip.get(g.st, {})
    out = {"baud": num(p.get("BaudRate"), 115200)}
    par = p.get("Parity", "")
    out["parity"] = "ODD" if "ODD" in par else ("EVEN" if "EVEN" in par else "NONE")
    out["stop"] = "TWO" if "2" in p.get("StopBits", "") else "ONE"
    return out

def i2c_params(ioc, g):
    p = ioc.ip.get(g.st, {})
    mode = p.get("I2C_Speed_Mode", "")
    hz = {"I2C_Fast_Plus": 1000000, "I2C_Fast": 400000, "I2C_Standard": 100000}.get(mode)
    sp = num(p.get("Speed"))
    if hz is None and sp:
        hz = 1000000 if sp >= 1000 else (400000 if sp >= 400 else 100000)
    return {"hz": hz or 100000, "explicit": hz is not None}

def spi_params(ioc, g):
    p = ioc.ip.get(g.st, {})
    return {"mode": "PERIPHERAL" if "SLAVE" in p.get("Mode", "") else "CONTROLLER",
            "pol": "1" if "HIGH" in p.get("CLKPolarity", "") else "0",
            "pha": "1" if "2EDGE" in p.get("CLKPhase", "") else "0",
            "bits": 16 if "16BIT" in p.get("DataSize", "") else 8,
            "baud": num(re.sub(r"[^0-9.]", "", p.get("CalculateBaudRate", "").split(" ")[0] or "") or None, None),
            "unit": p.get("CalculateBaudRate", "")}

def st_timer_clock(ioc, st):
    n = int(re.sub(r"\D", "", st))
    keys = ["RCC.APBTimFreq_Value"] + (["RCC.APB1TimFreq_Value"] if n in (2, 3, 4, 5, 6, 7, 12, 13, 14) else ["RCC.APB2TimFreq_Value"]) + ["RCC.APBFreq_Value", "RCC.HCLKFreq_Value"]
    for k in keys:
        v = num(ioc.props.get(k))
        if v:
            return float(v)
    return None

TI_TIMER_HZ = 32e6

def pwm_params(ioc, g):
    p = ioc.ip.get(g.st, {})
    psc, arr = num(p.get("Prescaler"), 0), num(p.get("Period"), None)
    clk = st_timer_clock(ioc, g.st)
    freq = None
    note = ""
    if arr is not None and clk:
        freq = clk / ((psc + 1) * (arr + 1))
    else:
        freq, note = 1000.0, "ST project sets no period; 1 kHz used"
    best = None
    for pre in range(1, 257):
        cnt = round(TI_TIMER_HZ / (pre * freq))
        if 2 <= cnt <= 65535:
            best = (pre, cnt)
            break
    if best is None:
        best = (256, 65535) if freq < 1 else (1, 2)
        note = (note + "; " if note else "") + f"{freq:g} Hz is outside the 16-bit timer's range at 32 MHz"
    duty = {}
    for r in g.roles:
        pulse = None
        for k, v in p.items():
            if k.startswith("Pulse") and k.endswith(r):
                pulse = num(v)
        duty[r] = round(100.0 * pulse / (arr + 1), 1) if (pulse is not None and arr) else 50
    mode = "pwm"
    for k in p:
        if "Input_Capture" in k or "Input Capture" in k:
            mode = "capture"
        elif "Output Compare" in k and mode == "pwm":
            mode = "compare"
    return {"freq": freq, "pre": best[0], "cnt": best[1], "duty": duty, "mode": mode, "note": note}

# ---------------------------------------------------------------- identifiers
def ident(s):
    s = re.split(r"[\s\[]", s.strip())[0]       # CubeMX keeps the label up to the first space or bracket
    s = re.sub(r"\W+", "_", s).strip("_").upper() or "X"
    return ("P_" + s) if s[0].isdigit() else s

def uniq(name, seen):
    n, i = name, 2
    while n in seen:
        n, i = f"{name}_{i}", i + 1
    seen.add(n)
    return n

# ---------------------------------------------------------------- the translation
LED_RE = re.compile(r"\b(LED|LD\d|LD_|RED|GREEN|BLUE|ORANGE|YELLOW)", re.I)
BTN_RE = re.compile(r"(BUTTON|BTN|\bB\d\b|\bSW\d|USER|PUSH|KEY|JOY)", re.I)

def uc_blocks(db):
    """The chip's UNICOMM blocks, in order (UC0, UC1, ...); [] on a chip with plain UART, I2C and SPI blocks."""
    names = {i for kind in ("uart", "i2c", "spi") for i in db["insts"].get(kind, ()) if re.fullmatch(r"UC\d+", i)}
    return sorted(names, key=lambda n: int(n[2:]))

def unicomm_reason(db, g, pick, groups):
    """Why a UART, I2C or SPI group got no UNICOMM block, in plain words: which blocks can carry it and who has them. None on a chip without UNICOMM blocks."""
    blocks = uc_blocks(db)
    if not blocks or g.gkind not in ("uart", "i2c", "spi"):
        return None
    can = [b for b in blocks if b in db["insts"][g.gkind]]
    taken = {}
    for gj, ch in pick.items():
        if ch and re.fullmatch(r"UC\d+", ch[0]):
            taken[ch[0]] = groups[gj].st
    kind = {"uart": "UART", "i2c": "I2C bus", "spi": "SPI bus"}[g.gkind]
    a_kind = ("an " if g.gkind == "i2c" else "a ") + kind
    need = ", ".join(sorted(g.roles))
    if not can:
        return f"{g.st} could not be placed: no {db['name']} block can be {a_kind}"
    busy = [f"{b} by {taken[b]}" for b in can if b in taken]
    free = [b for b in can if b not in taken]
    lead = f"{g.st} could not be placed: a UNICOMM block is one UART, I2C bus or SPI bus, {db['name']} has {len(blocks)} ({', '.join(blocks)}), and {a_kind} can use {', '.join(can)}"
    if free:
        return lead + f"; {', '.join(free)} {'is' if len(free) == 1 else 'are'} free but {'has' if len(free) == 1 else 'have'} no pads free for {need} together with the other peripherals"
    return lead + f"; {', '.join(busy)}"

def fault0_pads(db):
    """{pin: PINCM number} of the pads that carry TIMA FAULT0 (break input), from the SDK's device header: IOMUX_PINCMn_PF_TIMA_FAULT0 names them."""
    sdk = os.environ.get("MSPM0_SDK", "/Applications/ti/mspm0_sdk_2_11_00_07")
    hdr = os.path.join(sdk, "source", "ti", "devices", "msp", "m0p", db.get("device_dir", "").lower() + ".h")
    if not os.path.isfile(hdr):
        return {}
    cm = pincm_table(db["id"])
    rev = {v: k for k, v in cm.items()}
    out = {}
    for n in re.findall(r"#define IOMUX_PINCM(\d+)_PF_TIMA_FAULT0\b", open(hdr).read()):
        if int(n) in rev:
            out[rev[int(n)]] = int(n)
    return out

def place_cmpl_brk(db, groups, unsup, used, res):
    """A TIM CHxN item goes to the CCPn_CMPL pad of the chip timer its ST timer got (n is the chip channel its CHx took); a TIM BKIN item goes to a FAULT0 pad of that
    timer. Both only on a board the layer routes timers on and a TIMA instance; anything else keeps its unsupported entry. Fills g.ti_cmpl {k: (pin, signal)} and g.ti_brk (pin)."""
    if db["id"] not in TIM_ADC_ROUTED:
        return
    keep = []
    cm = pincm_table(db["id"])
    for u in unsup:
        sig = u.get("signal", "")
        mc = re.fullmatch(r"(?:S_)?TIM(\d+)_CH(\d)N", sig)
        mb = re.fullmatch(r"(?:S_)?TIM(\d+)_BKIN", sig)
        if u.get("code") not in ("tim-complementary", "tim-trigger") or not (mc or mb):
            keep.append(u)
            continue
        m = mc or mb
        g = next((x for x in groups if x.gkind == "tim" and x.st == "TIM" + m.group(1) and getattr(x, "ti_inst", None)), None)
        if g is None:
            keep.append(dict(u, reason=u["reason"] + "; no channel pin of the same ST timer is placed"))
            continue
        inst = g.ti_inst
        if not inst.startswith("TIMA"):
            keep.append(dict(u, reason=u["reason"] + f"; {inst} is not an advanced timer"))
            continue
        if mc:
            k = int(mc.group(2))
            main = g.ti_roles.get("CH%d" % k)
            if main:
                sigs = ["CCP%d_CMPL" % int(main[1][3:])]
            else:                                                  # no CHx pad: the channel takes the compare index of its CMPL pad, one no other channel of this timer has
                taken = {int(sg[3:]) for _, sg in g.ti_roles.values()} | set(getattr(g, "ti_cmpl_cc", {}).values())
                sigs = sorted((s for (kk, i, s) in db["by_fn"] if kk == "tim" and i == inst and s.endswith("_CMPL") and int(s[3]) not in taken), key=lambda s: (int(s[3]) != k - 1, s))
            c = sorted((pin_cost(db, p) + (0 if main or int(s[3]) == k - 1 else 1), p, s) for s in sigs for p in db["by_fn"].get(("tim", inst, s), []) if p not in used and pin_cost(db, p) is not None)
            if not c or "CH%d" % k in getattr(g, "ti_cmpl", {}):
                keep.append(dict(u, reason=u["reason"] + f"; {inst} has no free {'/'.join(sigs) or 'CMPL'} pad"))
                continue
            _, p, s = c[0]
            used.add(p)
            if not hasattr(g, "ti_cmpl"):
                g.ti_cmpl = {}
            g.ti_cmpl[k] = (p, s)
            if not main:
                if not hasattr(g, "ti_cmpl_cc"):
                    g.ti_cmpl_cc = {}
                g.ti_cmpl_cc[k] = int(s[3])
            res["mapped"].append({"st_pin": u["st_pin"], "st_signal": u["signal"], "ti_pin": p, "ti_fn": f"{inst}.{s}", "where": db["pins"][p]["hdr"] or "no header pin (chip pin only)",
                                  "cls": db["pins"][p]["cls"], "prefer": ""})
        else:
            pads = [(pin_cost(db, p), p) for p in fault0_pads(db) if p not in used and pin_cost(db, p) is not None]
            if not pads or getattr(g, "ti_brk", None):
                keep.append(dict(u, reason=u["reason"] + "; no free FAULT0 pad"))
                continue
            _, p = sorted(pads)[0]
            used.add(p)
            g.ti_brk = p
            res["mapped"].append({"st_pin": u["st_pin"], "st_signal": u["signal"], "ti_pin": p, "ti_fn": f"{inst}.FAULT0", "where": db["pins"][p]["hdr"] or "no header pin (chip pin only)",
                                  "cls": db["pins"][p]["cls"], "prefer": ""})
    unsup[:] = keep

def translate(ioc, db, vcp_name=None, force=None):
    groups, gpios, unsup, handled = extract(ioc)
    res = {"ioc": os.path.basename(ioc.path), "mcu": ioc.mcu, "board": db["name"], "mapped": [], "unmapped": [], "handled": [], "notes": []}
    # which UART carries the probe's serial port
    ug = [g for g in groups if g.gkind == "uart"]
    vcp = next((g for g in ug if g.st == vcp_name), None)      # the caller knows which UART the program prints on
    for g in ([] if vcp else ug):
        if any(re.search(r"VCP|STLK|ST-?LINK|USART_TX|USART_RX|UART_TX|UART_RX", (it.get("label") or ""), re.I) for it in g.roles.values()):
            vcp = g
            break
    if vcp is None:
        for g in ug:
            if g.st == "USART2" and "TX" in g.roles and g.roles["TX"]["st_pin"] in ("PA2", "PD5"):
                vcp = g
                break
    if vcp is None and ug:
        vcp = sorted(ug, key=lambda g: g.st)[0]
    wants = {id(vcp): "bc"} if vcp else {}
    # a UART group that cannot use the probe's pins must not be asked to
    force = {k: v for k, v in (force or {}).items()}                # {ST pin: TI pin}: the caller places these GPIO pins itself
    pick, nodes = solve(db, groups, wants, set(force.values()))
    res["solver_nodes"] = nodes
    used = {p for ch in pick.values() if ch for p, _ in ch[1].values()} | set(force.values())
    insts = []
    for gi, g in enumerate(groups):
        chosen = pick.get(gi)
        pins_st = {r: it["st_pin"] for r, it in g.roles.items()}
        if not chosen:
            why = unicomm_reason(db, g, pick, groups) or f"no {db['name']} instance of {g.gkind.upper()} can give all of {', '.join(sorted(g.roles))} on free pins together with the other peripherals"
            for r, it in g.roles.items():
                res["unmapped"].append({"st_pin": it["st_pin"], "st_signal": it["signal"], "code": "no-fit", "reason": why, "alt": nearest_alt(db, g, r)})
            continue
        inst, roles = chosen
        g.ti_inst, g.ti_roles = inst, roles
        used |= {p for p, _ in roles.values()}
        insts.append(g)
        for r, (pin, sig) in roles.items():
            used.add(pin)
            if r not in g.roles:                                   # filler pin: the ST project leaves this line unused
                res["notes"].append(f"{g.st}: {sig} placed on {pin} so SysConfig does not pick a clashing pin")
                continue
            res["mapped"].append({"st_pin": g.roles[r]["st_pin"], "st_signal": g.roles[r]["signal"], "ti_pin": pin, "ti_fn": f"{inst}.{sig}",
                                  "where": db["pins"][pin]["hdr"] or "no header pin (chip pin only)", "cls": db["pins"][pin]["cls"],
                                  "prefer": "probe serial pins" if db["pins"][pin]["cls"] == "bc" else ""})
        for r, it in g.roles.items():
            if r not in roles and g.gkind == "adc":
                res["unmapped"].append({"st_pin": it["st_pin"], "st_signal": it["signal"], "code": "adc-slots",
                                        "reason": f"{inst} has {db['adc_mem'][inst]} conversion slots; the ST project uses {len(g.roles)} channels",
                                        "alt": "sample the extra inputs in turn through the same slots"})
        # optional roles: CTS and RTS come as a pair (SysConfig's flow-control profile wants both), NSS alone
        want_opt = [r for r in OPTIONAL.get(g.gkind, ()) if r in g.roles]
        if g.gkind == "uart" and want_opt:
            want_opt = ["CTS", "RTS"]
        picked = {}
        for r in want_opt:
            sig = ROLE_TI[g.gkind][r]
            free = [p for p in db["by_fn"].get((g.gkind, inst, sig), []) if p not in used and p not in [x[0] for x in picked.values()] and pin_cost(db, p) is not None]
            free.sort(key=lambda p: pin_cost(db, p))
            if free:
                picked[r] = (free[0], sig)
        if g.gkind == "uart" and len(picked) < 2:
            picked = {}
        for r in want_opt:
            if r in picked:
                pin, sig = picked[r]
                g.ti_roles[r] = (pin, sig)
                used.add(pin)
                if r in g.roles:
                    res["mapped"].append({"st_pin": g.roles[r]["st_pin"], "st_signal": g.roles[r]["signal"], "ti_pin": pin, "ti_fn": f"{inst}.{sig}",
                                          "where": db["pins"][pin]["hdr"] or "no header pin (chip pin only)", "cls": db["pins"][pin]["cls"], "prefer": ""})
            elif r in g.roles:
                res["unmapped"].append({"st_pin": g.roles[r]["st_pin"], "st_signal": g.roles[r]["signal"], "code": "optional-pin",
                                        "reason": f"{inst} has no free pin pair for CTS and RTS" if g.gkind == "uart" else f"{inst} has no free pin for {ROLE_TI[g.gkind][r]}",
                                        "alt": "software chip select on a GPIO" if r == "NSS" else "leave flow control off"})
    place_cmpl_brk(db, groups, unsup, used, res)
    # GPIO items
    leds = [x["pin"] for x in db["leds"]]
    btns = [x["pin"] for x in db["buttons"]]
    def nfn(p):
        return len(db["pins"][p]["f"])
    order = sorted(gpios, key=lambda it: (0 if (it["gkind"] == "out" and LED_RE.search(it["label"] or "")) else 1 if (it["gkind"] == "exti" and BTN_RE.search(it["label"] or "")) else 2, it["st_pin"]))
    for it in order:
        want = None
        if it["gkind"] == "out" and LED_RE.search(it["label"] or ""):
            want = "led"
        elif it["gkind"] in ("exti", "in") and BTN_RE.search(it["label"] or ""):
            want = "button"
        best = None
        fp = force.get(it["st_pin"])
        if fp and fp in db["pins"] and fp[1] in LAYER_GPIO_PORTS.get(db["id"], "AB") and db["pins"][fp]["cls"] != "hard":
            best = ((0, 0, fp), fp)
        for p, d in ({} if best else db["pins"]).items():
            if p in used or p[1] not in LAYER_GPIO_PORTS.get(db["id"], "AB"):
                continue                                           # a pin on a port the layer's GPIO calls cannot drive would be moved and then do nothing
            c = pin_cost(db, p, want)
            if c is None:
                continue
            if want == "led":
                col = [w for w in ("RED", "GREEN", "BLUE") if w in (it["label"] or "").upper()]
                if col and col[0].lower() in db["pins"][p]["why"].lower():
                    c -= 4
            if it["gkind"] == "analog" and not any(k == "adc" for k, _, _ in d["f"]):
                continue
            key = (c, nfn(p), p)
            if best is None or key < best[0]:
                best = (key, p)
        if best is None:
            res["unmapped"].append({"st_pin": it["st_pin"], "st_signal": it["signal"], "code": "out-of-pins", "reason": f"no free {db['name']} pin left", "alt": "a board with more pins (G3519 or MSPM33)"})
            continue
        p = best[1]
        used.add(p)
        it["ti_pin"] = p
        res["mapped"].append({"st_pin": it["st_pin"], "st_signal": it["signal"], "ti_pin": p, "ti_fn": "GPIO", "where": db["pins"][p]["hdr"] or "no header pin (chip pin only)",
                              "cls": db["pins"][p]["cls"], "prefer": ("board " + db["pins"][p]["why"]) if db["pins"][p]["cls"] in ("led", "button") else ""})
    for u in unsup:
        res["unmapped"].append({"st_pin": u["st_pin"], "st_signal": u["signal"], "code": u["code"], "reason": u["reason"], "alt": add_table_alt(db, u)})
    for h in handled:
        res["handled"].append({"st_pin": h["st_pin"], "st_signal": h["signal"], "why": h["why"]})
    lost = []
    tim_routes_of(db, groups, ioc, lost)
    for st in lost:
        res["unmapped"].append({"st_pin": st, "st_signal": st, "code": "no-timer", "reason": f"no free {db['name']} timer left for the {st} time base (every chip timer has a route or belongs to the layer)",
                                "alt": "a board with more timers (G3519), or fewer ST timers"})
    return res, groups, order, ioc

def add_table_alt(db, u):
    code = u["code"]
    hint = ""
    if code == "mco":
        pins = db["by_fn"].get(("clkout", "SYSCTL", "CLK_OUT"), [])
        hint = pins and "; CLK_OUT pins: " + ", ".join(pins[:4])
    elif code == "can":
        pins = sorted({p for (k, i, s), ps in db["by_fn"].items() if k == "can" for p in ps})
        hint = ("; CAN-FD pins on this board: " + ", ".join(pins[:6])) if pins else "; this chip has no CAN-FD block"
    elif code == "dac":
        pins = sorted({p for (k, i, s), ps in db["by_fn"].items() if k == "dac" for p in ps})
        hint = ("; DAC output pin: " + ", ".join(pins[:3])) if pins else "; this chip has no DAC"
    elif code == "tim-complementary":
        pins = sorted({p for (k, i, s), ps in db["by_fn"].items() if k == "tim" and s.endswith("_CMPL") for p in ps})
        hint = ("; CMPL pins: " + ", ".join(pins[:5])) if pins else "; this chip has no complementary timer outputs"
    return u["alt"] + hint

def nearest_alt(db, g, role):
    kind = g.gkind
    if kind in ("uart", "i2c", "spi"):
        sig = ROLE_TI[kind][role]
        n = sum(1 for (k, i, s) in db["by_fn"] if k == kind and s == sig)
        if n == 0:
            return f"this chip has no {kind.upper()} {sig} function; use another block or a software driver"
        return f"free another instance or reduce the other peripherals; {n} instance(s) carry {sig}"
    if kind == "tim":
        return "split the channels across two ST timers, or use fewer PWM channels"
    if kind == "adc":
        return "fewer analog channels, or move one input to a free ADC pin in the board table"
    return "none"

# ---------------------------------------------------------------- outputs: SysConfig script
def sc(db, pin):
    """The pin's name inside SysConfig, which on some devices carries the analog function (PA17/OPA1.IN0-)."""
    return db["pins"][pin].get("sc", pin)

def hdr_text(db):
    return f"""/**
 * Generated by ioc2ti.py from an STM32CubeMX project, for {db['name']}.
 * Pins come from TI's own device data; read the report next to this file before building.
 * @cliArgs --device "{db['device_dir']}" --part "Default" --package "{db['package']}"
 * @v2CliArgs --device "{db['device']}" --package "{db['package']}"
 */
// @cliArgs --board {db['sysconfig_board']} --rtos nortos
"""

def rolesn_has_flow(g):
    return bool(set(g.ti_roles) & {"CTS", "RTS"})

def emit_syscfg(ioc, db, res, groups, gpios):
    L = [hdr_text(db)]
    mods = []
    seen = set()
    body = []
    clk = ioc.sysclk()
    body.append("// ---- clock tree summary (ST project vs TI default)")
    body.append(f"// ST: SYSCLK {clk/1e6:g} MHz" if clk else "// ST: no clock frequency in the project")
    body.append("// TI: default clock tree from SysConfig (MCLK 32 MHz, no PLL); the layer's clock settings follow the HAL calls the program makes")
    kinds = collections.defaultdict(list)
    for g in groups:
        if getattr(g, "ti_inst", None):
            kinds[g.gkind].append(g)
    if kinds["uart"]:
        mods.append('const UART = scripting.addModule("/ti/driverlib/UART", {}, false);')
    if kinds["i2c"]:
        mods.append('const I2C = scripting.addModule("/ti/driverlib/I2C", {}, false);')
    if kinds["spi"]:
        mods.append('const SPI = scripting.addModule("/ti/driverlib/SPI", {}, false);')
    pwm = [g for g in kinds["tim"]]
    if pwm:
        mods.append('const PWM = scripting.addModule("/ti/driverlib/PWM", {}, false);')
    if kinds["adc"]:
        mods.append(f'const ADC = scripting.addModule("/ti/driverlib/{db["adc_module"]}", {{}}, false);')
    gp_out = [it for it in gpios if it.get("ti_pin") and it["gkind"] == "out"]
    gp_in = [it for it in gpios if it.get("ti_pin") and it["gkind"] in ("in", "exti", "analog")]
    if gp_out or gp_in:
        mods.append('const GPIO = scripting.addModule("/ti/driverlib/GPIO", {}, false);')
    mods.append('const Board = scripting.addModule("/ti/driverlib/Board", {}, false);')
    mods.append('const SYSCTL = scripting.addModule("/ti/driverlib/SYSCTL");')
    var = 0
    sdk_dbg = db["sdk"] == "mspm33"
    for g in kinds["uart"]:
        var += 1
        v = f"UART{var}"
        mods.append(f"const {v} = UART.addInstance();")
        P = uart_params(ioc, g)
        body.append(f"\n// {g.st} -> {g.ti_inst}")
        body.append(f'{v}.$name = "FR_{g.st}";')
        if not g.ti_inst.startswith("UC") or True:
            body.append(f'{v}.peripheral.$assign = "{g.ti_inst}";')
        if rolesn_has_flow(g):
            body.append(f'{v}.profile = "CONFIG_PROFILE_3";')
        body.append(f"{v}.targetBaudRate = {int(P['baud'])};")
        body.append(f'{v}.parity = "{P["parity"]}";')
        if P["stop"] == "TWO":
            body.append(f'{v}.stopBits = "TWO";')
        rolesn = set(g.ti_roles)
        if rolesn >= {"TX", "RX"} or not (rolesn & {"TX", "RX"}):
            pass
        elif "TX" in rolesn:
            body.append(f'{v}.direction = "TX";')
        else:
            body.append(f'{v}.direction = "RX";')
        body.append(f'{v}.enabledInterrupts = ["RX"];')
        for r, (pin, sig) in g.ti_roles.items():
            body.append(f'{v}.peripheral.{sig.lower()}Pin.$assign = "{sc(db, pin)}";')
    var = 0
    for g in kinds["i2c"]:
        var += 1
        v = f"I2C{var}"
        mods.append(f"const {v} = I2C.addInstance();")
        P = i2c_params(ioc, g)
        body.append(f"\n// {g.st} -> {g.ti_inst}")
        body.append(f'{v}.$name = "FR_{g.st}";')
        body.append(f'{v}.peripheral.$assign = "{g.ti_inst}";')
        body.append(f"{v}.basicEnableController = true;")
        body.append(f"{v}.basicControllerBusSpeed = {P['hz']};")
        for r, (pin, sig) in g.ti_roles.items():
            body.append(f'{v}.peripheral.{sig.lower()}Pin.$assign = "{sc(db, pin)}";')
    var = 0
    for g in kinds["spi"]:
        var += 1
        v = f"SPI{var}"
        mods.append(f"const {v} = SPI.addInstance();")
        P = spi_params(ioc, g)
        body.append(f"\n// {g.st} -> {g.ti_inst}")
        body.append(f'{v}.$name = "FR_{g.st}";')
        body.append(f'{v}.peripheral.$assign = "{g.ti_inst}";')
        if P["mode"] == "PERIPHERAL":
            body.append(f'{v}.mode = "PERIPHERAL";')
        else:
            bitrate = 500000
            body.append(f"{v}.targetBitRate = {bitrate};")
        if P["pol"] == "1":
            body.append(f'{v}.polarity = "1";')
        if P["pha"] == "1":
            body.append(f'{v}.phase = "1";')
        if P["bits"] != 8:
            body.append(f"{v}.dataSize = {P['bits']};")
        if "NSS" in g.ti_roles:
            body.append(f'{v}.chipSelect = ["0"];')
        else:
            body.append(f'{v}.frameFormat = "MOTO3";')
        pm = {"SCLK": "sclk", "PICO": "mosi", "POCI": "miso", "CS0": "cs0"}
        for r, (pin, sig) in g.ti_roles.items():
            body.append(f'{v}.peripheral.{pm[sig]}Pin.$assign = "{sc(db, pin)}";')
    var = 0
    for g in pwm:
        P = pwm_params(ioc, g)
        g.pwm = P
        if P["mode"] != "pwm":
            body.append(f"\n// {g.st} {P['mode']} channels reserved on {g.ti_inst}: {', '.join(p for p, _ in g.ti_roles.values())}; configure a TIMER {P['mode']} instance in the GUI (not generated)")
            continue
        var += 1
        v = f"PWM{var}"
        mods.append(f"const {v} = PWM.addInstance();")
        body.append(f"\n// {g.st} -> {g.ti_inst}" + (f"  ({P['note']})" if P["note"] else ""))
        body.append(f'{v}.$name = "FR_{g.st}";')
        body.append(f'{v}.peripheral.$assign = "{g.ti_inst}";')
        body.append(f"{v}.clockPrescale = {P['pre']};")
        body.append(f"{v}.timerCount = {P['cnt']};")
        cmpl_only = sorted(set(getattr(g, "ti_cmpl_cc", {}).values()) - {int(sg[3:]) for _, sg in g.ti_roles.values()})
        body.append(f"{v}.ccIndex = [{', '.join(str(c) for c in sorted({int(sg[3:]) for _, sg in g.ti_roles.values()} | set(cmpl_only)))}];")
        if cmpl_only:                                               # the PWM module enables a complementary output only on an enabled compare channel, and then
            body.append(f"// compare channel(s) {', '.join(map(str, cmpl_only))}: complementary output only; SysConfig also picks a free CCPn pad for the channel's main output (no pad of the project)")
        for r, (pin, sig) in sorted(g.ti_roles.items()):
            k = int(sig[3:])
            body.append(f'{v}.peripheral.ccp{k}Pin.$assign = "{sc(db, pin)}";')
            body.append(f'{v}.PWM_CHANNEL_{k}.$name = "FR_{g.st}_{r}";')
            body.append(f"{v}.PWM_CHANNEL_{k}.dutyCycle = {P['duty'][r]:g};")
        cmpl = getattr(g, "ti_cmpl", {})
        if cmpl:                                                    # CHxN pads: the complementary output of the same compare channel; the layer sets the dead band at run time
            body.append(f"{v}.ccIndexCmpl = [{', '.join(str(int(sg[3])) for _, sg in sorted(cmpl.values(), key=lambda x: x[1]))}];")
            for k, (pin, sg) in sorted(cmpl.items()):
                body.append(f'{v}.peripheral.ccp{int(sg[3])}Pin_cmpl.$assign = "{sc(db, pin)}";')
    var = 0
    for g in kinds["adc"]:
        var += 1
        v = f"ADC{var}"
        mods.append(f"const {v} = ADC.addInstance();")
        body.append(f"\n// {g.st} -> {g.ti_inst}: ST channels {', '.join(sorted(g.roles, key=lambda r: int(r[2:])))}")
        body.append(f'{v}.$name = "FR_{g.st}";')
        body.append(f'{v}.peripheral.$assign = "{g.ti_inst}";')
        chans = sorted(g.ti_roles.items(), key=lambda kv: int(kv[0][2:]))
        if db["adc_module"] == "ADC12":
            if len(chans) > 1:
                body.append(f'{v}.samplingOperationMode = "sequence";')
                body.append(f"{v}.endAdd = {len(chans) - 1};")
            for i, (r, (pin, sig)) in enumerate(chans):
                body.append(f'{v}.adcMem{i}chansel = "DL_ADC12_INPUT_CHAN_{sig}";')
                body.append(f'{v}.peripheral.adcPin{sig}.$assign = "{sc(db, pin)}";')
        else:
            n = len(chans)
            body.append(f"{v}.enabledSEQs = [\"ADC_SEQ_NUMBER1\"];")
            body.append(f"{v}.seq1Enable = true;")
            body.append(f"{v}.enabledSOCs = [{', '.join(chr(34) + 'ADC_SOC_NUMBER%d' % i + chr(34) for i in range(n))}];")
            if n > 1:
                body.append(f'{v}.seqEndSOC = "ADC_SOC_NUMBER{n - 1}";')
            for i, (r, (pin, sig)) in enumerate(chans):
                body.append(f'{v}.soc{i}Channel = "ADC_CH_ADCIN_{sig}";')
                body.append(f'{v}.peripheral.adcPin{sig}.$assign = "{sc(db, pin)}";')
    def gpio_block(mod, items, nm, outputs):
        nonlocal var
        body.append(f"\n// GPIO {'outputs' if outputs else 'inputs and interrupts'}")
        body.append(f'{mod}.$name = "{nm}";')
        body.append(f"{mod}.associatedPins.create({len(items)});")
        seen_n = set()
        for i, it in enumerate(items):
            a = it["attrs"]
            name = uniq(ident(it["label"] or it["st_pin"]), seen_n)
            it["ti_name"] = name
            pre = f"{mod}.associatedPins[{i}]"
            body.append(f'{pre}.$name = "{name}";')
            if not outputs:
                body.append(f'{pre}.direction = "INPUT";')
            pull = a.get("GPIO_PuPd", a.get("GPIO_Pu", ""))
            if not outputs:
                body.append(f'{pre}.internalResistor = "{"PULL_UP" if "PULLUP" in pull else "PULL_DOWN" if "PULLDOWN" in pull else "NONE"}";')
            elif "SET" in a.get("PinState", ""):
                body.append(f'{pre}.initialValue = "SET";')
            if it["gkind"] == "exti":
                edge = a.get("GPIO_ModeDefaultEXTI", "")
                body.append(f"{pre}.interruptEn = true;")
                body.append(f'{pre}.polarity = "{"RISE_FALL" if "RISING_FALLING" in edge else "RISE" if "RISING" in edge else "FALL"}";')
            body.append(f'{pre}.pin.$assign = "{sc(db, it["ti_pin"])}";')
    if gp_out:
        gpio_block("GPIO1", gp_out, "FR_GPIO_OUT", True)
        mods.append("const GPIO1 = GPIO.addInstance();")
    if gp_in:
        gpio_block("GPIO2", gp_in, "FR_GPIO_IN", False)
        mods.append("const GPIO2 = GPIO.addInstance();")
    body.append("")
    for prop in db.get("sysctl", ["forceDefaultClkConfig", "clockTreeEn"]):
        body.append(f"SYSCTL.{prop} = true;")
    if sdk_dbg:
        body.append('Board.peripheral.$assign = "DEBUGSS";\nBoard.peripheral.swclkPin.$assign = "PA20";\nBoard.peripheral.swdioPin.$assign = "PA19";\nSYSCTL.peripheral.$assign = "SYSCTL";')
    # declarations must precede use
    decl = [m for m in mods if m.startswith("const") and ".addInstance()" not in m]
    inst = [m for m in mods if ".addInstance()" in m]
    # modules before their instances
    out = L + ["/**\n * Import the modules used in this configuration.\n */"]
    for m in decl:
        out.append(m)
    for m in inst:
        out.append(m)
    out.append("\n/**\n * Write custom configuration values to the imported modules.\n */")
    out.extend(body)
    return "\n".join(out) + "\n"

# ---------------------------------------------------------------- routes: one chip block and its pins per ST instance
# The layer follows these on the chips whose UART, I2C and SPI are plain blocks, and on the LP-MSPM0G5187, whose UNICOMM blocks each take one of the three
# modes (a block of its own per ST instance). The LP-MSPM33C321A and the small boards keep the layer's fixed blocks.
ROUTED_BOARDS = ("mspm0g3507", "mspm0g3519", "mspm0l2228", "mspm0g5187")
UNICOMM_ROUTED = ("mspm0g5187",)                 # boards whose routes name UNICOMM blocks (UCn): the UART base is the block's UART registers, the DMA triggers have their own names
UC_PER_INST = 20                                 # pad combinations kept per UNICOMM block for one ST instance
TIM_ADC_ROUTED = ("mspm0g3507", "mspm0g3519", "mspm0l2228")   # timer and ADC routes: the LP-MSPM0G5187 keeps the layer's own timers and ADC pins
LAYER_GPIO_PORTS = {"mspm33c321a": "ABC", "mspm0g3519": "ABC"}      # ports HAL_GPIO_* reaches on each board; every other board: A and B
ROUTE_KINDS = (("uart", "USART_TypeDef", ("TX", "RX"), ("USART1", "USART2", "USART3", "USART4", "USART5", "USART6", "UART4", "UART5", "UART7", "UART8", "LPUART1", "LPUART2")),
               ("i2c", "I2C_TypeDef", ("SDA", "SCL"), ("I2C1", "I2C2", "I2C3", "I2C4")),
               ("spi", "SPI_TypeDef", ("SCK", "MOSI", "MISO"), ("SPI1", "SPI2", "SPI3", "SPI4", "SPI5", "SPI6")))

def pincm_table(board_id):
    """{'PA10': 21, ...}: the PINCM number of each pin, from the layer's generated table for the board."""
    layer = os.path.dirname(HERE)
    p = os.path.join(layer, "fr_pincm_g3507.h") if board_id == "mspm0g3507" else os.path.join(layer, "boards", board_id, "fr_pincm.h")
    out = {}
    for port, body in re.findall(r"FR_PINCM_([ABC])\[32\] = \{([^}]*)\}", open(p).read()):
        for n, v in enumerate(body.split(",")):
            if int(v): out[f"P{port}{n}"] = int(v)
    return out

def routes_of(db, groups):
    """One entry per mapped UART, I2C and SPI group: {st, kind, block, pins: [(role, pin, signal, pincm)]}; [] on a board the layer does not route."""
    if db["id"] not in ROUTED_BOARDS:
        return []
    cm = pincm_table(db["id"])
    out = []
    for kind, _, roles, _ in ROUTE_KINDS:
        for g in groups:
            if g.gkind != kind or not getattr(g, "ti_inst", None):
                continue
            pins = [(r, g.ti_roles[r][0], g.ti_roles[r][1], cm[g.ti_roles[r][0]]) if r in g.ti_roles else (r, None, None, None) for r in roles]
            out.append({"st": g.st, "kind": kind, "block": g.ti_inst, "pins": pins})
    return out

# ---- timers and ADC channels: one route per ST timer in the project and per ST ADC channel
TIM_PER_INST = 12
# chip timers the layer keeps for itself on each routed board: TIMG8 is ST's LPTIM1 (stm32_hal_more.c); on the LP-MSPM0L2228 TIMG12 is the RTC wake-up and TIMG5 the low-power timer
TIM_RESERVED = {"mspm0g3507": {"TIMG8"}, "mspm0g3519": {"TIMG8"}, "mspm0l2228": {"TIMG12", "TIMG5"}}
# chip timers whose interrupt handler the layer already defines (TIMG0, TIMG6, TIMG7, TIMA0 by ST's names; TIMG6 is TIMG8 and TIMG7 is TIMG4 on the LP-MSPM0L2228)
TIM_LAYER_VECTORS = {"mspm0g3507": {"TIMG0", "TIMG6", "TIMG7", "TIMA0", "TIMG8"}, "mspm0g3519": {"TIMG0", "TIMG6", "TIMG7", "TIMA0", "TIMG8"},
                     "mspm0l2228": {"TIMG0", "TIMG8", "TIMG4", "TIMA0", "TIMG12", "TIMG5"}}
# the chip timer each ST timer name has when no route moves it (the layer header's own table)
TIM_LAYER_DEFAULT = {"TIM1": "TIMG7", "TIM3": "TIMG7", "TIM2": "TIMG6", "TIM5": "TIMG6", "TIM4": "TIMA0", "TIM8": "TIMA0", "TIM6": "TIMG0", "TIM7": "TIMG0",
                     "TIM9": "TIMG6", "TIM10": "TIMG6", "TIM11": "TIMG6", "TIM12": "TIMG6", "TIM13": "TIMG6", "TIM14": "TIMG0", "TIM15": "TIMG6", "TIM16": "TIMG0", "TIM17": "TIMG0"}
TIM_LAYER_ALIAS = {"mspm0l2228": {"TIMG6": "TIMG8", "TIMG7": "TIMG4"}}
# ST interrupt names the layer header defines for each timer; a route points them at the chip timer's interrupt
TIM_ST_IRQS = {"TIM1": ["TIM1_BRK_UP_TRG_COM_IRQn", "TIM1_CC_IRQn", "TIM1_UP_TIM10_IRQn", "TIM1_BRK_TIM9_IRQn", "TIM1_TRG_COM_TIM11_IRQn", "TIM1_UP_TIM16_IRQn", "TIM1_IRQn"],
               "TIM8": ["TIM8_UP_TIM13_IRQn", "TIM8_CC_IRQn", "TIM8_BRK_TIM12_IRQn", "TIM8_TRG_COM_TIM14_IRQn", "TIM8_IRQn"],
               "TIM6": ["TIM6_IRQn", "TIM6_DAC_IRQn", "TIM6_DAC_LPTIM1_IRQn"], "TIM7": ["TIM7_IRQn", "TIM7_LPTIM2_IRQn"]}
for _n in (2, 3, 4, 5, 9, 10, 11, 12, 13, 14, 15, 16, 17):
    TIM_ST_IRQS.setdefault(f"TIM{_n}", [f"TIM{_n}_IRQn"])

def _tnum(st):
    return int(re.sub(r"\D", "", st))

def pin_code(pin):
    """port letter and number in one byte pair: A0 is 0, B0 is 32, C0 is 64."""
    return "ABC".index(pin[1]) * 32 + int(pin[2:])

def tim_routes_of(db, groups, ioc, lost=None):
    """One entry per ST timer of the project: {st, block, pins: [(role n, pin, ccp index, signal, pincm)]}; [] on a board the layer does not route or a project with no timer.
    A timer with pins keeps the chip timer the pin step gave it; one with no pin (a time base) gets a free chip timer of its own. A project timer that finds none is
    appended to `lost` (when given): it has no route, and its ST name points at a chip timer with no route (Init returns HAL_ERROR)."""
    if db["id"] not in TIM_ADC_ROUTED:
        return []
    names = {g.st for g in groups if g.gkind == "tim"} | {k for k in ioc.ip if re.fullmatch(r"TIM\d+", k)}
    if not names:
        return []
    cm = pincm_table(db["id"])
    out, used = [], set()
    placed_names = {g.st for g in groups if g.gkind == "tim"}          # a timer with pins the solver could not place is already reported by its pins
    for g in groups:
        if g.gkind == "tim" and getattr(g, "ti_inst", None):
            pins = []
            for r, (pin, sig) in sorted(g.ti_roles.items()):
                pins.append((int(r[2:]), pin, int(sig[3:]), sig, cm[pin]))
            ent = {"st": g.st, "block": g.ti_inst, "pins": pins}
            if getattr(g, "ti_cmpl", None):
                ent["cmpl"] = [(k, pin, int(sig[3]), sig, cm[pin]) for k, (pin, sig) in sorted(g.ti_cmpl.items())]
            if getattr(g, "ti_cmpl_cc", None):
                ent["cmpl_cc"] = dict(g.ti_cmpl_cc)
            if getattr(g, "ti_brk", None):
                ent["brk"] = (g.ti_brk, cm[g.ti_brk])
            out.append(ent)
            used.add(g.ti_inst)
    n_ccp = {i: len({s for (k, ii, s) in db["by_fn"] if k == "tim" and ii == i}) for i in db["insts"]["tim"]}
    free = sorted((i for i in db["insts"]["tim"] if i not in used and i not in TIM_RESERVED.get(db["id"], ())), key=lambda i: (n_ccp[i], i))
    have = {o["st"] for o in out}
    for st in sorted(names - have, key=_tnum):
        if free:
            out.append({"st": st, "block": free.pop(0), "pins": []})
        elif lost is not None and st not in placed_names:
            lost.append(st)
    # a name the project does not use must not land on a chip timer a route took
    alias = TIM_LAYER_ALIAS.get(db["id"], {})
    taken = {o["block"] for o in out}
    spare = list(free)
    for st, blk in TIM_LAYER_DEFAULT.items():
        if st in names:
            continue
        real = alias.get(blk, blk)
        if real in taken:
            if spare:
                out.append({"st": st, "block": spare[0], "pins": [], "unused": True})
    return out

def adc_routes_of(db, groups):
    """One entry per mapped ST ADC channel: {st, block, st_ch, ti_ch, pin, pincm}."""
    if db["id"] not in TIM_ADC_ROUTED:
        return []
    cm = pincm_table(db["id"])
    out = []
    for g in groups:
        if g.gkind == "adc" and getattr(g, "ti_inst", None):
            for r, (pin, sig) in sorted(g.ti_roles.items(), key=lambda kv: int(kv[0][2:])):
                out.append({"st": g.st, "block": g.ti_inst, "st_ch": int(r[2:]), "ti_ch": int(sig), "pin": pin, "pincm": cm[pin]})
    return out

def emit_tim_adc_routes(db, tims, adcs, lost=()):
    H = []
    v2 = any(r.get("cmpl") or r.get("brk") for r in tims)
    if tims:
        H += ["/* Timer routes: each ST timer of the project has its own chip timer. cm is the pin's IOMUX index and cc the chip compare channel of ST channel 1 to 4 (0xFF: no pin);",
              " * pin is the port letter times 32 plus the pin number. A timer with no pin is a time base on a chip timer of its own. */",
              "#define FR_ST_TIM_ROUTES 1",
              "typedef struct { uint32_t base; uint8_t irq, cm[4], cc[4], pin[4]; uint32_t pf[4];%s } fr_st_tim_route_t;" % (" uint8_t cmpl_cm[4], cmpl_pin[4], brk_n, brk_cm, brk_pin; uint32_t cmpl_pf[4], brk_pf;" if v2 else "")]
        if v2:
            H.insert(len(H) - 1, "/* CHxN and BKIN: cmpl_cm, cmpl_pin and cmpl_pf are the CCPn_CMPL pad of ST channel 1 to 4 (cm 0xFF: none); brk_n is the TIMA fault input of the break pad (0xFF: none) */\n#define FR_ST_TIM_ROUTES_V2 1")
        for st in lost:                                            # no route: the name points at a layer-owned chip timer that has none, so Init returns HAL_ERROR
            H.append(f"#undef {st}\n#define {st} ((TIM_TypeDef *){sorted(TIM_RESERVED[db['id']])[0]}_BASE)   /* no chip timer left */")
        for r in tims:
            H.append(f"#undef {r['st']}\n#define {r['st']} ((TIM_TypeDef *){r['block']}_BASE)")
            for irq in TIM_ST_IRQS.get(r["st"], []):
                H.append(f"#ifdef {irq}\n#undef {irq}\n#define {irq} {r['block']}_INT_IRQn\n#endif")
        H.append("static const fr_st_tim_route_t fr_st_tim_routes[] = {")
        for r in tims:
            if r.get("unused"):
                continue
            cms, ccs, pns, pfs = ["0xFF"] * 4, ["0xFF"] * 4, ["0xFF"] * 4, ["0"] * 4
            for n, pin, cc, sig, c in r["pins"]:
                cms[n - 1], ccs[n - 1], pns[n - 1], pfs[n - 1] = f"IOMUX_PINCM{c}", str(cc), str(pin_code(pin)), f"IOMUX_PINCM{c}_PF_{r['block']}_{sig}"
            where = ", ".join(f"CH{n} {pin} (CCP{cc})" for n, pin, cc, _, _ in r["pins"]) or "no pin"
            tail = ""
            if v2:
                ccm, cpn, cpf = ["0xFF"] * 4, ["0xFF"] * 4, ["0"] * 4
                for k, cc in r.get("cmpl_cc", {}).items():
                    ccs[k - 1] = str(cc)                       # a channel with only a CHxN pad: its compare index is the pad's
                for k, pin, cc, sig, c in r.get("cmpl", []):
                    ccm[k - 1], cpn[k - 1], cpf[k - 1] = f"IOMUX_PINCM{c}", str(pin_code(pin)), f"IOMUX_PINCM{c}_PF_{r['block']}_{sig}"
                bn, bcm, bpn, bpf = ("0", f"IOMUX_PINCM{r['brk'][1]}", str(pin_code(r["brk"][0])), f"IOMUX_PINCM{r['brk'][1]}_PF_TIMA_FAULT0") if r.get("brk") else ("0xFF", "0xFF", "0", "0")
                tail = f", {{{', '.join(ccm)}}}, {{{', '.join(cpn)}}}, {bn}, {bcm}, {bpn}, {{{', '.join(cpf)}}}, {bpf}"
                where += "".join(f"; CH{k}N {pin} ({sig})" for k, pin, _, sig, _ in r.get("cmpl", [])) + (f"; BKIN {r['brk'][0]} (FAULT0)" if r.get("brk") else "")
            H.append(f"  {{{r['block']}_BASE, {r['block']}_INT_IRQn, {{{', '.join(cms)}}}, {{{', '.join(ccs)}}}, {{{', '.join(pns)}}}, {{{', '.join(pfs)}}}{tail}}},   /* {r['st']} -> {r['block']}: {where} */")
        H.append("  {0, 0, {0, 0, 0, 0}, {0, 0, 0, 0}, {0, 0, 0, 0}, {0, 0, 0, 0}}")
        H.append("};")
        extra = sorted({r["block"] for r in tims if not r.get("unused") and r["block"] not in TIM_LAYER_VECTORS.get(db["id"], ())})
        H.append("/* chip timers whose interrupt handler the layer does not define itself: it defines these (stm32_hal_mspm0.c) */")
        H.append("#define FR_ST_TIM_VECTORS(X) " + " ".join(f"X({b})" for b in extra))
        H.append("")
    if adcs:
        H += ["/* ADC routes: ST channel number of an ST ADC to its chip ADC input and pin. ST's ADC names move to the chip ADC the route names. */",
              "#define FR_ST_ADC_ROUTES 1",
              "typedef struct { uint32_t base; uint8_t st_ch, ti_ch, cm, pin; } fr_st_adc_route_t;"]
        for st in sorted({r["st"] for r in adcs}):
            blk = next(r["block"] for r in adcs if r["st"] == st)
            H.append(f"#undef {st}\n#define {st} ((ADC_TypeDef *){blk}_BASE)")
        H.append("static const fr_st_adc_route_t fr_st_adc_routes[] = {")
        for r in adcs:
            H.append(f"  {{{r['block']}_BASE, {r['st_ch']}, {r['ti_ch']}, IOMUX_PINCM{r['pincm']}, {pin_code(r['pin'])}}},   /* {r['st']} channel {r['st_ch']} -> {r['block']} input {r['ti_ch']}: {r['pin']} */")
        H.append("  {0, 0, 0, 0, 0}")
        H.append("};")
        for n in range(16):
            H.append(f"#ifndef ADC_CHANNEL_{n}\n#define ADC_CHANNEL_{n} {n}u\n#endif")
        H.append("")
    return H

def emit_routes(db, routes):
    if not routes:
        return []
    uc = db["id"] in UNICOMM_ROUTED                                # UNICOMM chip: a block is one of UART, I2C or SPI; the names below differ (stm32_hal_unicomm.inc)
    H = ["/* Routes: each ST UART, I2C and SPI instance in the project has its own chip block and pins. The ST name becomes that block's address,",
         " * and HAL_UART_Init, HAL_I2C_Init and HAL_SPI_Init take the pins, interrupt and DMA triggers from these tables (stm32_hal_mspm0.c, FR_ST_ROUTES).",
         " * A name the project does not use points at a block with no route: its Init returns HAL_ERROR. cm is the pin's IOMUX index, 0xFF for no pin. */",
         "#define FR_ST_ROUTES 1",
         "typedef struct { uint32_t base; uint8_t irq, dma_tx, dma_rx, cm[3], pf[3]; } fr_st_route_t;"]
    if uc:
        H += ["/* UNICOMM chip: a UART's address is its block's UART registers (UCn_UART_BASE), an I2C or SPI address is the block's own (UCn_BASE). The layer's DriverLib handle",
              " * for a UART follows from it: UCn is a pointer to the block's instance table, not its peripheral address, so fr_uc_block picks it from the block's UCn_BASE. */",
              "static inline UNICOMM_Inst_Regs *fr_uc_block(uintptr_t b) { return b == UC0_BASE ? UC0 : b == UC1_BASE ? UC1 : b == UC2_BASE ? UC2 : UC3; }",
              "#undef FR_DLUART", "#define FR_DLUART(i) fr_uc_block((uintptr_t)(i) + UC_UART_OFFSET)",
              "#undef FR_DLSPI", "#define FR_DLSPI(i) fr_uc_block((uintptr_t)(i))"]
    blocks = uc_blocks(db) if uc else []
    for kind, typ, roles, names in ROUTE_KINDS:
        mine = [r for r in routes if r["kind"] == kind]
        if not mine:
            continue                                               # the project has none of this kind: the layer's own names stay
        used = {r["block"] for r in mine}
        free = sorted(db["insts"][kind] - used)
        base = lambda blk: f"{blk}_UART_BASE" if uc and kind == "uart" else f"{blk}_BASE"
        for r in mine:
            H.append(f"#undef {r['st']}\n#define {r['st']} (({typ} *){base(r['block'])})")
            if kind == "uart":
                H.append(f"#undef {r['st']}_IRQn\n#define {r['st']}_IRQn {r['block']}_INT_IRQn")
        if uc:                                                     # the other ST names point at a block that cannot be this kind, so no route has their address
            nope = [b for b in blocks if b not in db["insts"][kind]]
            for n in names:
                if n not in {r["st"] for r in mine}:
                    H.append(f"#undef {n}\n#define {n} (({typ} *){nope[0] if nope else blocks[0]}_BASE)   /* no route: Init returns HAL_ERROR */")
        elif free:                                                 # the other ST names leave the routed blocks alone
            for n in names:
                if n not in {r["st"] for r in mine}:
                    H.append(f"#undef {n}\n#define {n} (({typ} *){free[0]}_BASE)")
        H.append(f"static const fr_st_route_t fr_st_{kind}_routes[] = {{")
        for r in mine:
            cms = ", ".join(f"IOMUX_PINCM{c}" if c else "0xFF" for _, _, _, c in r["pins"]) + (", 0xFF" if len(r["pins"]) < 3 else "")
            pfs = ", ".join(f"IOMUX_PINCM{c}_PF_{r['block']}_{s}" if c else "0" for _, _, s, c in r["pins"]) + (", 0" if len(r["pins"]) < 3 else "")
            dma = (f"DMA_{r['block']}_TX_BD_TRIG, DMA_{r['block']}_RX_BD_TRIG" if uc else f"DMA_{r['block']}_TX_TRIG, DMA_{r['block']}_RX_TRIG") if kind == "uart" else "0, 0"
            where = ", ".join(f"{role} {pin}" for role, pin, _, _ in r["pins"] if pin)
            H.append(f"  {{{base(r['block'])}, {r['block']}_INT_IRQn, {dma}, {{{cms}}}, {{{pfs}}}}},   /* {r['st']} -> {r['block']}: {where} */")
        H.append("  {0, 0, 0, 0, {0, 0, 0}, {0, 0, 0}}")
        H.append("};")
    for kind, _, _, _ in ROUTE_KINDS:
        if not any(r["kind"] == kind for r in routes):
            H.append(f"static const fr_st_route_t fr_st_{kind}_routes[] = {{ {{0, 0, 0, 0, {{0, 0, 0}}, {{0, 0, 0}}}} }};")
    H.append("static inline const fr_st_route_t *fr_st_route(const fr_st_route_t *t, const void *inst) {")
    H.append("  for (; t->base; t++) if (t->base == (uint32_t)(uintptr_t)inst) return t;")
    H.append("  return 0;")
    H.append("}")
    H.append("")
    return H

# ---------------------------------------------------------------- outputs: st_pinmap.h
def emit_header(ioc, db, res, groups, gpios):
    H = [f"/* st_pinmap.h: generated by ioc2ti.py from {res['ioc']} for {db['name']}. Do not edit.",
         " * ST pin -> TI pin table and ST peripheral -> TI instance names. The layer uses it when built with -DFR_ST_PINMAP. */",
         "#ifndef FR_ST_PINMAP_H", "#define FR_ST_PINMAP_H", "#include <stdint.h>", ""]
    pm = []
    for it in gpios:
        if it.get("ti_pin"):
            pm.append((it["st_pin"], it["ti_pin"], it["label"], it.get("ti_name")))
    for g in groups:
        if getattr(g, "ti_inst", None):
            for r, (pin, sig) in g.ti_roles.items():
                if r not in g.roles:
                    continue
                pm.append((g.roles[r]["st_pin"], pin, g.roles[r].get("label", ""), None))
    pm = sorted(set((a, b, c, d) for a, b, c, d in pm))
    H.append("/* GPIO: ST (port letter, pin number) -> TI (port letter, pin number). Ports other than A and B (C on the LP-MSPM0G3519 and the LP-MSPM33C321A) need a layer that has them. */")
    H.append("typedef struct { char st_port; uint8_t st_pin; char ti_port; uint8_t ti_pin; } fr_st_pin_t;")
    H.append("static const fr_st_pin_t fr_st_pinmap[] = {")
    for st, ti, label, _ in pm:
        H.append(f"  {{'{st[1]}', {int(st[2:])}, '{ti[1]}', {int(ti[2:])}}},   /* {st} -> {ti}{'  ' + db['pins'][ti]['hdr'] if db['pins'][ti]['hdr'] else ''}{'  ' + label if label else ''} */")
    H.append("  {0, 0, 0, 0}")
    H.append("};")
    H.append("static inline int fr_st_pin_lookup(char st_port, unsigned st_pin, char *ti_port, unsigned *ti_pin) {")
    H.append("  for (const fr_st_pin_t *e = fr_st_pinmap; e->st_port; e++)")
    H.append("    if (e->st_port == st_port && e->st_pin == st_pin) { *ti_port = e->ti_port; *ti_pin = e->ti_pin; return 1; }")
    H.append("  return 0;")
    H.append("}")
    H.append("")
    H.append("/* Peripherals: ST name -> the instance in the generated ti_msp_dl_config.h (FR_<ST name>_INST) and the chip block it uses. */")
    for g in groups:
        if getattr(g, "ti_inst", None):
            H.append(f"#define FR_ST_{g.st}_TI_INST  FR_{g.st}_INST        /* {g.ti_inst} */")
            H.append(f'#define FR_ST_{g.st}_TI_BLOCK "{g.ti_inst}"')
    H.append("")
    H += emit_routes(db, res.get("routes", []))
    H += emit_tim_adc_routes(db, res.get("tim_routes", []), res.get("adc_routes", []), res.get("tim_lost", []))
    H.append("/* CubeMX user labels (main.h), for projects that carry no main.h. Each keeps its ST pin; the table above redirects it. */")
    H.append("#ifdef FR_ST_PINMAP_LABELS")
    seen = set()
    for pin, a in ioc.pins.items():
        lab = a.get("GPIO_Label")
        if lab and a.get("Signal") not in (None, "") and any(pin == x[0] for x in pm):
            n = uniq(re.sub(r"\W", "_", re.split(r"[\s\[]", lab.strip())[0]), seen)
            port = "GPIO" + pin[1]
            H.append(f"#ifndef {n}_Pin\n#define {n}_Pin GPIO_PIN_{pin[2:]}\n#define {n}_GPIO_Port {port}\n#endif")
    H.append("#endif")
    H.append("")
    H.append("""/* Hook the layer calls (behind FR_ST_PINMAP; stm32_hal_mspm0.h includes this file last): the ST pin becomes the TI pin before any register is touched.
 * ST ports C to H do not exist on the chip; here they become distinct markers, so the table can tell PC13 from PD13. */
#include <stdint.h>
#undef GPIOC
#undef GPIOD
#undef GPIOE
#undef GPIOF
#undef GPIOG
#undef GPIOH
#define GPIOC ((GPIO_TypeDef *)0x43u)
#define GPIOD ((GPIO_TypeDef *)0x44u)
#define GPIOE ((GPIO_TypeDef *)0x45u)
#define GPIOF ((GPIO_TypeDef *)0x46u)
#define GPIOG ((GPIO_TypeDef *)0x47u)
#define GPIOH ((GPIO_TypeDef *)0x48u)
#ifdef GPIOC_BASE
#define FR_TI_GPIOC ((GPIO_TypeDef *)GPIOC_BASE)   /* the chip's own port C (LP-MSPM0G3519): a pin the table sends to PC lands here; the marker above is ST's PC */
#else
#define FR_TI_GPIOC ((GPIO_TypeDef *)0)
#endif
static inline char fr_st_port_letter(const GPIO_TypeDef *p) {
  if (p == GPIOA) return 'A';
  if (p == GPIOB) return 'B';
  uintptr_t v = (uintptr_t)p;
  return (v >= 0x43u && v <= 0x48u) ? (char)v : 0;
}
static inline int fr_st_remap1(GPIO_TypeDef **port, uint32_t *mask) {
  char tp; unsigned tpin, n;
  if (!*mask || (*mask & (*mask - 1))) return 0;               /* one pin at a time */
  for (n = 0; n < 32 && !(*mask & (1u << n)); n++) {}
  char sp = fr_st_port_letter(*port);
  if (!sp || !fr_st_pin_lookup(sp, n, &tp, &tpin)) return 0;
  *port = (tp == 'A') ? GPIOA : (tp == 'B') ? GPIOB : (tp == 'C') ? FR_TI_GPIOC : (GPIO_TypeDef *)0;
  *mask = 1u << tpin;
  return 1;
}
/* HAL_GPIO_Init may carry several pins: split them, remap each, and call it again once per pin. */
static inline int fr_st_init_split(GPIO_TypeDef *port, GPIO_InitTypeDef *in) {
  static int busy;
  uint32_t m, hit = 0;
  if (busy || !fr_st_port_letter(port)) return 0;
  for (m = 0; m < 32; m++) { char tp; unsigned tpin; if ((in->Pin >> m) & 1u && fr_st_pin_lookup(fr_st_port_letter(port), m, &tp, &tpin)) hit = 1; }
  if (!hit) return 0;
  busy = 1;
  for (m = 0; m < 32; m++) {
    if (!((in->Pin >> m) & 1u)) continue;
    GPIO_InitTypeDef c = *in; GPIO_TypeDef *p = port; uint32_t mk = 1u << m;
    fr_st_remap1(&p, &mk);
    c.Pin = mk;
    HAL_GPIO_Init(p, &c);
  }
  busy = 0;
  return 1;
}
""")
    H.append("#endif /* FR_ST_PINMAP_H */")
    return "\n".join(H) + "\n"

# ---------------------------------------------------------------- outputs: report
def status_of(res):
    m, u = len(res["mapped"]), len(res["unmapped"])
    if m == 0 and u == 0:
        return "trivial"
    if u == 0:
        return "full"
    return "partial" if m else "none"

def emit_report(ioc, db, res, groups, gpios):
    st = status_of(res)
    L = [f"# {res['ioc']} on {db['name']}", "",
         f"ST part {ioc.mcu}. Result: **{st}** ({len(res['mapped'])} pins mapped, {len(res['unmapped'])} not mapped, {len(res['handled'])} handled without a pin).", "",
         "## Pins mapped", "", "| ST pin | ST function | TI pin | TI function | Where on the board | Note |", "|---|---|---|---|---|---|"]
    for x in sorted(res["mapped"], key=lambda x: x["st_pin"]):
        note = x["prefer"] or ({"hard": "avoid", "soft": "shared with a board part"}.get(x["cls"], ""))
        L.append(f"| {x['st_pin']} | {x['st_signal']} | {x['ti_pin']} | {x['ti_fn']} | {x['where']} ({x['ti_pin']}) | {note} |".replace(f"({x['ti_pin']}) ({x['ti_pin']})", f"({x['ti_pin']})"))
    if not res["mapped"]:
        L.append("| none | | | | | |")
    L += ["", "## Not mapped", ""]
    if res["unmapped"]:
        L += ["| ST pin | ST function | Why | Nearest alternative |", "|---|---|---|---|"]
        for x in sorted(res["unmapped"], key=lambda x: x["st_pin"]):
            L.append(f"| {x['st_pin']} | {x['st_signal']} | {x['reason']} | {x['alt']} |")
    else:
        L.append("Nothing.")
    L += ["", "## Handled without a pin", ""]
    if res["handled"]:
        for x in res["handled"]:
            L.append(f"- {x['st_pin']} {x['st_signal']}: {x['why']}")
    else:
        L.append("None.")
    L += ["", "## Peripheral instances", ""]
    for g in groups:
        if getattr(g, "ti_inst", None):
            extra = ""
            if g.gkind == "tim" and hasattr(g, "pwm"):
                extra = f" ({g.pwm['mode']}, {g.pwm['freq']:g} Hz target, prescale {g.pwm['pre']}, count {g.pwm['cnt']}{'; ' + g.pwm['note'] if g.pwm['note'] else ''})"
            L.append(f"- {g.st} -> {g.ti_inst}{extra}")
    clk = ioc.sysclk()
    if res["notes"]:
        L += ["", "## Notes", ""] + [f"- {n}" for n in res["notes"]]
    L += ["", "## Clock tree", "", (f"ST project runs at {clk/1e6:g} MHz. " if clk else "") + "The generated script keeps SysConfig's default clock tree (MCLK 32 MHz). Timer and baud settings above are computed for that clock."]
    return "\n".join(L) + "\n"

# ---------------------------------------------------------------- driver
def convert(ioc_path, board, out_dir, name=None, write=True, vcp=None, force=None):
    db = load_board(board)
    ioc = Ioc(ioc_path)
    res, groups, gpios, _ = translate(ioc, db, vcp, force)
    res["routes"] = routes_of(db, groups)
    res["tim_lost"] = []
    res["tim_routes"] = tim_routes_of(db, groups, ioc, res["tim_lost"])
    res["adc_routes"] = adc_routes_of(db, groups)
    res["status"] = status_of(res)
    name = name or os.path.splitext(os.path.basename(ioc_path))[0]
    syscfg = emit_syscfg(ioc, db, res, groups, gpios)
    header = emit_header(ioc, db, res, groups, gpios)
    report = emit_report(ioc, db, res, groups, gpios)
    if write:
        os.makedirs(out_dir, exist_ok=True)
        open(os.path.join(out_dir, name + ".syscfg"), "w").write(syscfg)
        open(os.path.join(out_dir, "st_pinmap.h"), "w").write(header)
        open(os.path.join(out_dir, name + ".report.md"), "w").write(report)
        json.dump(res, open(os.path.join(out_dir, name + ".map.json"), "w"), indent=1)
    return res, syscfg, header, report

if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("ioc")
    ap.add_argument("--board", required=True, help="a file name in afdb/ without .json, for example mspm0g3507")
    ap.add_argument("--out", default=".")
    ap.add_argument("--name")
    a = ap.parse_args()
    res, *_ = convert(a.ioc, a.board, a.out, a.name)
    print(f"{res['ioc']} -> {res['board']}: {res['status']}: {len(res['mapped'])} mapped, {len(res['unmapped'])} not mapped, {len(res['handled'])} handled; files in {a.out}")
