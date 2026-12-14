#!/usr/bin/env python3
"""fit.py: which TI part fits an STM32CubeMX project?

    python3 fit.py project.ioc [--linker FILE] [--vcp USART2] [--out DIR] [--json]
    python3 fit.py --corpus <folder of .ioc files> --out <folder>       (distribution over many files)

Runs ioc2ti's own solver against every board in afdb/ without writing a file, and compares what the project asks for (UART, I2C and SPI instances,
timer PWM channels, ADC inputs, DAC, CAN, USB, pins, flash, RAM, clock) with what each chip has. Writes FIT.md and fit.json to --out, or prints.
It covers only the boards in the database (the list is in the output). Method and limits: ../port/FIT-AND-REPORT.md."""
import argparse, collections, csv, json, os, re, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import ioc2ti  # noqa: E402  (read only: this file never edits it)

REPO = os.path.abspath(os.path.join(HERE, "..", "..", "..", ".."))
# Order breaks ties: the boards the layer has run on most come first.
ORDER = ["mspm0g3507", "mspm0g3519", "mspm0g5187", "mspm0l2228", "mspm0l1306", "mspm0c1104", "mspm33c321a"]
# ioc2ti.UNSUP: "USB device exists only on the G5187 and the MSPM33".
CHIP_USB = {"mspm0g5187", "mspm33c321a"}
# ST's flash-size letter in the part name (the letter after the pin-count letter). A letter not in this table is "unknown".
FLASH_CODE = {"3": 8, "4": 16, "6": 32, "8": 64, "B": 128, "C": 256, "D": 384, "E": 512, "F": 768, "G": 1024, "H": 1536, "I": 2048, "Z": 192}
NAME_RX = re.compile(r"^STM32[A-Z]{1,2}[0-9A-Z]{2,4}?([A-Z])([0-9A-Z])([A-Z])([0-9x])[A-Z0-9]?$")


def uc_block(inst):
    return inst.split("_")[0] if inst.startswith("UC") else inst


# ---------------------------------------------------------------- what the chips have
_BOARDS = {}

def board_ids():
    return [b for b in ORDER if os.path.exists(os.path.join(HERE, "afdb", b + ".json"))] + \
           sorted(f[:-5] for f in os.listdir(os.path.join(HERE, "afdb")) if f.endswith(".json") and f[:-5] not in ORDER)

def chip_csv():
    """flash, RAM and top clock of each board from data/boards.csv (None when the file or the row is missing)."""
    out = {}
    try:
        for r in csv.DictReader(open(os.path.join(REPO, "data", "boards.csv"), newline="")):
            def n(k):
                try: return float(r[k])
                except (KeyError, ValueError, TypeError): return None
            out[r["board"]] = {"flash_kb": n("flash_kb"), "ram_kb": n("ram_kb"), "clock_mhz": n("clock_mhz"), "core": r.get("core")}
    except OSError:
        pass
    return out

def chip(board, csvd):
    if board in _BOARDS: return _BOARDS[board]
    db = ioc2ti.load_board(board)
    usable = [p for p, d in db["pins"].items() if d["cls"] != "hard"]
    kinds = {}
    for k in ("uart", "i2c", "spi"):
        kinds[k] = sorted({uc_block(i) for i in db["insts"].get(k, ())})
    blocks = sorted({b for k in kinds.values() for b in k})
    tims = {}
    for inst in db["insts"].get("tim", ()):
        tims[inst] = sorted({s for (k, i, s) in db["by_fn"] if k == "tim" and i == inst and not s.endswith("_CMPL")})
    cmpl = sum(1 for (k, i, s) in db["by_fn"] if k == "tim" and s.endswith("_CMPL"))
    adc_pins = {p for (k, i, s), ps in db["by_fn"].items() if k == "adc" for p in ps if db["pins"][p]["cls"] != "hard"}
    gp = ioc2ti.LAYER_GPIO_PORTS.get(board, "AB")
    c = {"id": board, "name": db["name"], "db": db, "uart": len(kinds["uart"]), "i2c": len(kinds["i2c"]), "spi": len(kinds["spi"]), "serial_blocks": len(blocks),
         "pwm_timers": len([t for t, ch in tims.items() if ch]), "pwm_max_channels": max([len(ch) for ch in tims.values()] or [0]), "pwm_channels": sum(len(ch) for ch in tims.values()),
         "complementary": cmpl, "adc_inputs": len(adc_pins), "adc_per_instance": max(list(db.get("adc_mem", {}).values()) or [len(adc_pins)]),
         "dac": "dac" in db["insts"], "can": "can" in db["insts"], "usb": board in CHIP_USB, "pins": len(usable),
         "gpio_pins": len([p for p in usable if p[1] in gp]), "routed": board in ioc2ti.ROUTED_BOARDS}
    c.update({k: csvd.get(board, {}).get(k) for k in ("flash_kb", "ram_kb", "clock_mhz")})
    _BOARDS[board] = c
    return c


# ---------------------------------------------------------------- what the project asks for
def st_part(ioc, linker=None):
    """The ST part: flash decoded from the name's flash letter, RAM only from a linker script. Anything else is the string "unknown"."""
    p = ioc.props
    name = p.get("Mcu.UserName") or ""
    full = p.get("Mcu.Name") or ""
    out = {"name": name or full or "unknown", "flash_kb": "unknown", "ram_kb": "unknown", "flash_from": "", "ram_from": ""}
    m = NAME_RX.match(name)
    if m and m.group(2) in FLASH_CODE:
        out["flash_kb"], out["flash_from"] = FLASH_CODE[m.group(2)], f"flash letter {m.group(2)} of {name}"
    elif m:
        out["flash_from"] = f"flash letter {m.group(2)} of {name} is not in the decode table"
    elif name: out["flash_from"] = f"{name} does not follow ST's naming"
    else: out["flash_from"] = "the .ioc has no Mcu.UserName"
    if linker and os.path.exists(linker):
        with open(linker, errors="replace") as fh: t = fh.read()
        def size(region):
            r = re.search(r"\b" + region + r"\b[^:]*:[^\n]*?LENGTH\s*=\s*(\d+)\s*([KkMm]?)", t)
            if not r: return None
            return int(r.group(1)) * {"": 1 / 1024, "k": 1, "K": 1, "m": 1024, "M": 1024}[r.group(2)]
        ram, fl = size("RAM"), size("FLASH")
        if ram: out["ram_kb"], out["ram_from"] = ram, "the project's linker script (RAM region)"
        if fl: out["flash_kb"], out["flash_from"] = fl, "the project's linker script (FLASH region)"
    if out["ram_kb"] == "unknown": out["ram_from"] = "RAM is not in the part name: give a linker script (frl port folder does)"
    return out


def needs_of(ioc):
    groups, gpios, unsup, handled = ioc2ti.extract(ioc)
    ips = sorted({v for k, v in ioc.props.items() if re.match(r"Mcu\.IP\d+$", k)})
    def inst(rx, kind):
        return sorted({i for i in ips if re.match(rx, i)} | {g.st for g in groups if g.gkind == kind})
    tg = [g for g in groups if g.gkind == "tim"]
    ag = [g for g in groups if g.gkind == "adc"]
    code = collections.Counter(u["code"] for u in unsup)
    n = {"uart": inst(r"^(USART|UART|LPUART)\d+$", "uart"), "i2c": inst(r"^I2C\d+$", "i2c"), "spi": inst(r"^SPI\d+$", "spi"),
         "pwm_timers": sorted(g.st for g in tg), "pwm_channels": sum(len(g.roles) for g in tg), "pwm_max_channels": max([len(g.roles) for g in tg] or [0]),
         "complementary": code.get("tim-complementary", 0), "adc_inputs": sum(len(g.roles) for g in ag), "adc_max_inputs": max([len(g.roles) for g in ag] or [0]),
         "dac": sorted({i for i in ips if re.match(r"^DAC\d*$", i)}) or (["DAC"] if code.get("dac") else []),
         "can": sorted({i for i in ips if re.match(r"^(FD)?CAN\d*$", i)}) or (["CAN"] if code.get("can") else []),
         "usb": sorted({i for i in ips if re.match(r"^USB", i)}) or (["USB"] if code.get("usb") else []),
         "gpio_pins": len(gpios), "clock_hz": ioc.sysclk()}
    return n, (groups, gpios, unsup, handled)


# ---------------------------------------------------------------- one board
def check(cond_ok, label, need, have, why, source="chip", soft=False):
    return {"what": label, "need": need, "have": have, "ok": bool(cond_ok), "soft": soft, "source": source, "text": why}

def fit_board(ioc, n, st, board, csvd, vcp=None):
    c = chip(board, csvd)
    res, groups, _, _ = ioc2ti.translate(ioc, c["db"], vcp, None)
    ch = []
    for kind, label in (("uart", "UART"), ("i2c", "I2C"), ("spi", "SPI")):
        need = len(n[kind])
        if not need: continue
        ok = need <= c[kind]
        ch.append(check(ok, label + " instances", need, c[kind], "" if ok else f"needs {need} {label}{'s' if need > 1 else ''}, chip has {c[kind]}"))
        if ok and need > 1 and not c["routed"]:
            ch.append(check(False, label + " instances on the layer", need, 1, f"needs {need} {label}s ({', '.join(n[kind])}); the chip has {c[kind]} but the layer drives one on this board "
                            "(only the LP-MSPM0G3507, G3519 and L2228 give each ST instance its own block)", source="layer"))
    serial = sum(len(n[k]) for k in ("uart", "i2c", "spi"))
    if serial > 1 and any(b.startswith("UC") for b in ioc2ti.load_board(board)["insts"].get("uart", ())):
        ok = serial <= c["serial_blocks"]
        ch.append(check(ok, "serial blocks (UART, I2C and SPI share them)", serial, c["serial_blocks"], "" if ok else f"needs {serial} serial instances, chip has {c['serial_blocks']} blocks that each do one of UART, I2C or SPI"))
    if n["pwm_channels"]:
        ok = n["pwm_channels"] <= c["pwm_channels"] and len(n["pwm_timers"]) <= c["pwm_timers"] and n["pwm_max_channels"] <= c["pwm_max_channels"]
        why = "" if ok else (f"needs {len(n['pwm_timers'])} PWM timers ({n['pwm_channels']} channels, up to {n['pwm_max_channels']} on one), chip has {c['pwm_timers']} timers with pins "
                             f"({c['pwm_channels']} channels, up to {c['pwm_max_channels']} on one)")
        ch.append(check(ok, "timer PWM channels", n["pwm_channels"], c["pwm_channels"], why))
    if n["complementary"]:
        ok = c["complementary"] > 0
        ch.append(check(ok, "complementary PWM outputs", n["complementary"], c["complementary"], "" if ok else f"needs {n['complementary']} complementary outputs, chip has no complementary timer outputs"))
        if ok: ch.append(check(False, "complementary PWM outputs placed", n["complementary"], 0, "the chip has complementary outputs on TIMA; the pin step does not place them, so a person does", source="tool", soft=True))
    if n["adc_inputs"]:
        ok = n["adc_inputs"] <= c["adc_inputs"] and n["adc_max_inputs"] <= c["adc_per_instance"]
        ch.append(check(ok, "ADC inputs", n["adc_inputs"], c["adc_inputs"], "" if ok else f"needs {n['adc_inputs']} ADC inputs ({n['adc_max_inputs']} on one converter), chip has {c['adc_inputs']} ({c['adc_per_instance']} per converter)"))
    for k, label in (("dac", "DAC"), ("can", "CAN"), ("usb", "USB")):
        if not n[k]: continue
        ok = bool(c[k])
        ch.append(check(ok, label, len(n[k]), int(bool(c[k])), "" if ok else f"needs {label} ({', '.join(n[k])}), this chip has none"))
        if ok: ch.append(check(False, label + " pins placed", len(n[k]), 0, f"the chip has {label}; the pin step and the layer do not place it yet, so a person does", source="tool", soft=True))
    if n["gpio_pins"]:
        ok = n["gpio_pins"] <= c["gpio_pins"]
        ch.append(check(ok, "GPIO pins", n["gpio_pins"], c["gpio_pins"], "" if ok else f"needs {n['gpio_pins']} GPIO pins, chip has {c['gpio_pins']} on the ports the layer drives"))
    # the solver's own answer: what could not be placed on this board
    unplaced = [{"st_pin": u["st_pin"], "signal": u["st_signal"], "code": u["code"], "reason": u["reason"], "alt": u["alt"]} for u in res["unmapped"]]
    warn = []
    clk = n["clock_hz"]
    if clk and c["clock_mhz"]:
        if clk > c["clock_mhz"] * 1e6:
            warn.append({"what": "clock", "text": f"the project asks for {clk / 1e6:g} MHz, the chip's top is {c['clock_mhz']:g} MHz: delays and baud rates are converted, code that counts CPU cycles runs slower by {clk / (c['clock_mhz'] * 1e6):.2f} times"})
    elif clk: warn.append({"what": "clock", "text": f"the project asks for {clk / 1e6:g} MHz; this chip's top clock is unknown"})
    for k, label in (("flash_kb", "flash"), ("ram_kb", "RAM")):
        s, t = st[k], c[k]
        if isinstance(s, (int, float)) and t is not None and t < s:
            warn.append({"what": label, "text": f"the ST part has {s:g} kB of {label}, this chip {t:g} kB: fine only if the program is smaller than the chip (the build tells; the part's size is not the program's)"})
    return {"id": board, "name": c["name"], "checks": ch, "unplaced": unplaced, "warnings": warn, "solver_status": ioc2ti.status_of(res),
            "have": {k: c[k] for k in ("uart", "i2c", "spi", "serial_blocks", "pwm_timers", "pwm_channels", "adc_inputs", "dac", "can", "usb", "pins", "gpio_pins", "flash_kb", "ram_kb", "clock_mhz")}}


# ---------------------------------------------------------------- all boards, ranked
def fit_ioc(path, linker=None, vcp=None, boards=None):
    ioc = ioc2ti.Ioc(path)
    csvd = chip_csv()
    st = st_part(ioc, linker)
    n, _ = needs_of(ioc)
    ids = list(boards or board_ids())
    rows = [fit_board(ioc, n, st, b, csvd, vcp) for b in ids]
    # a pin no board in the database places, with the same reason, is the project's, not the board's
    key = lambda r: {(u["st_pin"], u["code"]) for u in r["unplaced"]}
    common = set.intersection(*[key(r) for r in rows]) if rows else set()
    for r in rows:
        r["unplaced_common"] = [u for u in r["unplaced"] if (u["st_pin"], u["code"]) in common]
        r["unplaced"] = [u for u in r["unplaced"] if (u["st_pin"], u["code"]) not in common]
        r["misses"] = [c for c in r["checks"] if not c["ok"] and not c["soft"]]
        r["notes"] = [c for c in r["checks"] if not c["ok"] and c["soft"]]
        nmiss = len(r["misses"]) + len(r["unplaced"])
        r["verdict"] = "does not fit" if nmiss else ("fits, with open items" if r["warnings"] or r["notes"] or r["unplaced_common"] else "fits")
        r["score"] = [nmiss, len(r["unplaced"]), len(r["warnings"]), len(r["notes"]), ids.index(r["id"])]
    rows.sort(key=lambda r: r["score"])
    for i, r in enumerate(rows, 1): r["rank"] = i
    return {"ioc": os.path.basename(path), "st": st, "needs": {k: v for k, v in n.items()}, "boards": rows, "database": ids,
            "unplaced_everywhere": [{"st_pin": u["st_pin"], "signal": u["signal"], "reason": u["reason"]} for u in (rows[0]["unplaced_common"] if rows else [])],
            "coverage": "Covers only the boards in cubemx/afdb: " + ", ".join(ids) + ". A part that is not in that list is not compared."}


def unplaced_groups(r):
    """The pins the solver could not place on one board, one line per ST peripheral: 'TIM1 (PE9, PE11, PE13): no TIM instance gives all of CH1, CH2, CH3 ...'."""
    g = collections.OrderedDict()
    for u in r["unplaced"]:
        base = re.sub(r"^S_", "", u["signal"])
        base = re.sub(r"_(CH\d+N?|TX|RX|CTS|RTS|SCL|SDA|SMBA|SCK|MISO|MOSI|NSS|IN\d+|INP\d+|CK|DE)$", "", base)
        reason = re.sub(r"no \S+ instance of (\w+)", r"no \1 instance on this chip", u["reason"]).replace(r["name"], "this chip")
        g.setdefault((base, reason), []).append(u["st_pin"])
    return [f"{b} ({', '.join(sorted(p))}): {why}" if sorted(p) != [b] else f"{b}: {why}" for (b, why), p in g.items()]

def reason_of(r):
    return "; ".join([m["text"] for m in r["misses"]] + unplaced_groups(r))

def best_of(fit, allowed):
    """The best-ranked board among `allowed`, and one sentence on why."""
    rows = [r for r in fit["boards"] if r["id"] in allowed]
    r = rows[0]
    if r["verdict"] != "does not fit":
        others = [x for x in rows[1:] if x["verdict"] != "does not fit"]
        why = f"{r['name']} is the first of {len([x for x in rows if x['verdict'] != 'does not fit'])} boards that fit"
        if r["warnings"]: why += f" (open: {'; '.join(w['what'] for w in r['warnings'])})"
        elif others and others[0]["score"][:4] == r["score"][:4]: why += "; the next board fits as well, and this one is first in the layer's own order"
        return r, why + "."
    return r, f"no board fits cleanly; {r['name']} has the fewest misses ({reason_of(r) or 'none listed'})."


# ---------------------------------------------------------------- output
def to_markdown(fit, title=None):
    st, n = fit["st"], fit["needs"]
    L = [f"# {title or 'Which TI part fits ' + fit['ioc']}", "", fit["coverage"], ""]
    L += ["## Ranked", "", "| Rank | Board | Verdict | What does not fit | Open items |", "|---|---|---|---|---|"]
    for r in fit["boards"]:
        L.append(f"| {r['rank']} | {r['name']} | {r['verdict']} | {reason_of(r).replace('|', '/') or 'nothing'} | "
                 f"{'; '.join([w['what'] for w in r['warnings']] + [x['what'] for x in r['notes']]) or ''} |")
    L += ["", "Best fit first. Ranked by: what does not fit (instances, channels, pins the solver could not place), then open items; ties go in the layer's own board order. "
          "Flash, RAM and clock are open items, never a \"does not fit\": the ST part's size is not the program's size.", ""]
    if fit["unplaced_everywhere"]:
        L += ["### Not placed on any board in the database", "", *[f"- {u['st_pin']} {u['signal']}: {u['reason']}" for u in fit["unplaced_everywhere"]], ""]
    L += ["## What the project asks for", "", "| | Asked | How it was got |", "|---|---|---|",
          f"| ST part | {st['name']} | `Mcu.UserName` of the .ioc |",
          f"| Flash | {st['flash_kb'] if st['flash_kb'] == 'unknown' else str(st['flash_kb']) + ' kB'} | {st['flash_from']} |",
          f"| RAM | {st['ram_kb'] if st['ram_kb'] == 'unknown' else str(st['ram_kb']) + ' kB'} | {st['ram_from']} |",
          f"| Core clock | {(str(n['clock_hz'] / 1e6) + ' MHz') if n['clock_hz'] else 'not stated'} | `RCC.SYSCLKFreq_VALUE` |",
          f"| UART, I2C, SPI | {', '.join(n['uart']) or 'none'}; {', '.join(n['i2c']) or 'none'}; {', '.join(n['spi']) or 'none'} | peripherals the .ioc enables |",
          f"| Timer PWM | {n['pwm_channels']} channels on {', '.join(n['pwm_timers']) or 'no timer'}" + (f"; {n['complementary']} complementary outputs" if n["complementary"] else "") + " | `TIMx_CHy` pins |",
          f"| ADC inputs | {n['adc_inputs']} | `ADCx_INy` pins |",
          f"| DAC, CAN, USB | {', '.join(n['dac']) or 'no'}; {', '.join(n['can']) or 'no'}; {', '.join(n['usb']) or 'no'} | peripherals the .ioc enables |",
          f"| GPIO pins | {n['gpio_pins']} | pins set as GPIO |", ""]
    L += ["## Board by board", ""]
    for r in fit["boards"]:
        h = r["have"]
        L += [f"### {r['rank']}. {r['name']}: {r['verdict']}", "",
              f"Chip has: {h['uart']} UART, {h['i2c']} I2C, {h['spi']} SPI, {h['pwm_channels']} PWM channels on {h['pwm_timers']} timers, {h['adc_inputs']} ADC inputs, "
              f"DAC {'yes' if h['dac'] else 'no'}, CAN {'yes' if h['can'] else 'no'}, USB {'yes' if h['usb'] else 'no'}, {h['gpio_pins']} GPIO pins, "
              f"flash {h['flash_kb'] if h['flash_kb'] is None else str(h['flash_kb']) + ' kB'}, RAM {h['ram_kb'] if h['ram_kb'] is None else str(h['ram_kb']) + ' kB'}, "
              f"top clock {h['clock_mhz'] if h['clock_mhz'] is None else str(h['clock_mhz']) + ' MHz'}.".replace("None", "unknown"), ""]
        for m in r["misses"]: L.append(f"- Does not fit ({m['source']}): {m['text']}")
        for line, u in zip(unplaced_groups(r), r["unplaced"]): L.append(f"- Does not fit (pin): {line}")
        for u in r["unplaced"]: L.append(f"  - {u['st_pin']} {u['signal']}: nearest alternative: {u['alt']}")
        for m in r["notes"]: L.append(f"- Open: {m['text']}")
        for w in r["warnings"]: L.append(f"- Open: {w['text']}")
        if not (r["misses"] or r["unplaced"] or r["notes"] or r["warnings"]): L.append("- Nothing open.")
        L.append("")
    L += ["## Limits", "", "- Only the boards listed at the top. A chip that is not in the database is not compared.",
          "- The pins come from the same solver `ioc2ti.py` uses (header pins, SWD and reset left alone); a different solver run could place more.",
          "- \"Chip has\" comes from TI's SysConfig device data (instances and pin functions), `data/boards.csv` (flash, RAM, top clock) and the USB table in `ioc2ti.py`.",
          "- On the LP-MSPM0G5187 and the LP-MSPM33C321A, UART, I2C and SPI come out of the same blocks, counted by block name as `ioc2ti.py` counts them.",
          "- On a board without routes the layer drives one UART, one I2C and one SPI: a project that opens two of one kind is marked as a layer limit.",
          "- Timers and the ADC are the layer's own wiring on every board; the pin step only checks that the chip has the channels.",
          "- Nothing here ran on a board."]
    return "\n".join(L) + "\n"


# ---------------------------------------------------------------- many files
def run_corpus(root, out, boards=None):
    files = []
    for d, _, fs in os.walk(root): files += [os.path.join(d, f) for f in fs if f.endswith(".ioc")]
    files.sort()
    ids = list(boards or board_ids())
    fits = {b: collections.Counter() for b in ids}
    why = {b: collections.Counter() for b in ids}
    opens = {b: collections.Counter() for b in ids}
    best = collections.Counter(); none_fit = 0; errors = []; rows = []
    for f in files:
        try: r = fit_ioc(f, boards=ids)
        except Exception as e:
            errors.append([os.path.relpath(f, root), repr(e)]); continue
        top = r["boards"][0]
        best[top["id"] if top["verdict"] != "does not fit" else "(none)"] += 1
        if top["verdict"] == "does not fit": none_fit += 1
        for b in r["boards"]:
            fits[b["id"]][b["verdict"]] += 1
            for m in b["misses"]: why[b["id"]][m["what"] + (" (layer)" if m["source"] == "layer" else "")] += 1
            for m in b["notes"]: opens[b["id"]][m["what"]] += 1
            for m in b["warnings"]: opens[b["id"]][m["what"]] += 1
            if b["unplaced_common"]: opens[b["id"]]["pins no board places"] += 1
            for u in b["unplaced"]: why[b["id"]]["pin: " + u["code"]] += 1
        rows.append([os.path.relpath(f, root), top["id"], top["verdict"], r["st"]["flash_kb"]])
    summary = {"files": len(files), "errors": errors, "verdicts": {b: dict(fits[b]) for b in ids}, "first_choice": dict(best), "no_board_fits": none_fit,
               "reasons": {b: why[b].most_common(8) for b in ids}, "open_items": {b: opens[b].most_common(8) for b in ids}, "rows": rows}
    os.makedirs(out, exist_ok=True)
    json.dump(summary, open(os.path.join(out, "summary.json"), "w"), indent=1)
    L = [f"# Fit over {len(files)} .ioc files", "", f"Boards: {', '.join(ids)}. Errors (a crash on a file): {len(errors)}.", "",
         "| Board | Fits | Fits, with open items | Does not fit | Fits at all |", "|---|---|---|---|---|"]
    for b in ids:
        v = fits[b]; ok = v["fits"] + v["fits, with open items"]
        L.append(f"| {b} | {v['fits']} | {v['fits, with open items']} | {v['does not fit']} | {ok} ({100 * ok / max(1, len(files) - len(errors)):.0f}%) |")
    L += ["", f"First choice (best-ranked board per file): " + ", ".join(f"{k} {v}" for k, v in best.most_common()) + f". No board fits: {none_fit}.", "", "## Top reasons a board does not fit", ""]
    for b in ids:
        L += [f"**{b}**: " + ("; ".join(f"{k} ({v})" for k, v in why[b].most_common(6)) or "none"), ""]
    L += ["## Open items (files, per board)", "", "A file counts once per kind. Flash and RAM are open items only when the ST part is larger than the chip; RAM is unknown from an .ioc alone, so it never shows here.", ""]
    for b in ids:
        L += [f"**{b}**: " + ("; ".join(f"{k} ({v})" for k, v in opens[b].most_common(6)) or "none"), ""]
    open(os.path.join(out, "summary.md"), "w").write("\n".join(L) + "\n")
    return summary


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("ioc", nargs="?"); ap.add_argument("--linker"); ap.add_argument("--vcp"); ap.add_argument("--out"); ap.add_argument("--json", action="store_true")
    ap.add_argument("--corpus"); ap.add_argument("--boards")
    a = ap.parse_args()
    boards = a.boards.split(",") if a.boards else None
    if a.corpus:
        s = run_corpus(a.corpus, a.out or ".", boards)
        print(f"{s['files']} files, {len(s['errors'])} errors; summary in {a.out or '.'}"); return 1 if s["errors"] else 0
    if not a.ioc: ap.error("an .ioc file or --corpus")
    fit = fit_ioc(a.ioc, a.linker, a.vcp, boards)
    if a.out:
        os.makedirs(a.out, exist_ok=True)
        open(os.path.join(a.out, "FIT.md"), "w").write(to_markdown(fit)); json.dump(fit, open(os.path.join(a.out, "fit.json"), "w"), indent=1)
        print("wrote", os.path.join(a.out, "FIT.md"))
    else: print(json.dumps(fit, indent=1) if a.json else to_markdown(fit))
    return 0


if __name__ == "__main__":
    sys.exit(main())
