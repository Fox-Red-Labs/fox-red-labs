#!/usr/bin/env python3
"""Builds afdb/<board>.json, the pin-function table for one TI board, from TI's own SysConfig device data.

    python3 gen_afdb.py boards/mspm0g3507.spec.json            one board
    python3 gen_afdb.py --all                                  every boards/*.spec.json

Inputs: the board's spec (device folder, package, LED and button pins, backchannel UART, pins to avoid), the SysConfig
device JSON found through tools/frl/toolpath.py (never a hard-coded path), and data/boardviz/<id>.json for the printed
header labels. Output keys: pins -> {hdr, cls, why, f: [[kind, instance, signal], ...]}.
A new board is one new boards/<id>.spec.json and a run of this script."""
import argparse, collections, json, os, re, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, "../../../.."))

def sysconfig_root():
    p = subprocess.run([sys.executable, os.path.join(REPO, "tools/frl/toolpath.py"), "sysconfig", "--path"],
                       capture_output=True, text=True)
    if p.returncode or not p.stdout.strip():
        sys.exit("SysConfig not found (tools/frl/toolpath.py sysconfig)")
    r = p.stdout.strip()
    return os.path.dirname(r) if os.path.isfile(r) else r

def classify(fn):
    """TI signal name -> (kind, instance, signal) or None."""
    inst, _, sig = fn.partition(".")
    if not sig:
        return None
    if re.fullmatch(r"UART\d+", inst):
        return ("uart", inst, sig) if sig in ("TX", "RX", "CTS", "RTS") else None
    if re.fullmatch(r"SPI\d+", inst):
        s = sig.split("_")[0]
        return ("spi", inst, s) if s in ("SCLK", "PICO", "POCI") or re.fullmatch(r"CS\d", s) else None
    if re.fullmatch(r"I2C\d+", inst):
        return ("i2c", inst, sig) if sig in ("SDA", "SCL") else None
    if re.fullmatch(r"UC\d+(_\d+)?", inst):          # UNICOMM: one block, three personalities
        if sig in ("TX", "RX", "CTS", "RTS"):
            return ("uart", inst, sig)
        if sig in ("SDA", "SCL"):
            return ("i2c", inst, sig)
        s = sig.split("_")[0]
        if s in ("SCLK", "PICO", "POCI") or re.fullmatch(r"CS\d", s):
            return ("spi", inst, s)
        return None
    if re.fullmatch(r"TIM[AG]\d+(_\d+)?", inst):
        return ("tim", inst, sig) if re.fullmatch(r"CCP\d(_CMPL)?", sig) else None
    if re.fullmatch(r"ADC\d", inst) and sig.isdigit():
        return ("adc", inst, sig)
    if re.fullmatch(r"CANFD\d", inst) and sig in ("CANTX", "CANRX"):
        return ("can", inst, sig)
    if re.fullmatch(r"DAC\d", inst) and sig.startswith("OUT"):
        return ("dac", inst, sig)
    if fn == "SYSCTL.CLK_OUT":
        return ("clkout", "SYSCTL", "CLK_OUT")
    return None

def header_labels(boardviz):
    out = {}
    d = json.load(open(os.path.join(REPO, "data/boardviz", boardviz + ".json")))
    for p in d["parts"]:
        if p.get("type") != "ringheader" or "names" not in p or "pinno" not in p:
            continue
        for row_n, row_p in zip(p["names"], p["pinno"]):
            for name, no in zip(row_n, row_p):
                if re.fullmatch(r"P[ABC]\d+", name):
                    out[name] = f"J{(no - 1) // 10 + 1} pin {no}"
    return out

def build(spec_path):
    spec = json.load(open(spec_path))
    root = sysconfig_root()
    dev = spec["device_dir"]
    j = json.load(open(os.path.join(root, "dist/deviceData", dev, dev + ".json")))
    pname = {k: v["name"] for k, v in j["devicePins"].items()}
    ppname = {k: v["name"] for k, v in j["peripheralPins"].items()}
    pkg = next(p for p in j["packages"].values() if p["name"] == spec["package"])
    in_pkg = {pname[x["devicePinID"]] for x in pkg["packagePin"]}
    raw = collections.defaultdict(set)
    for m in j["muxes"]:
        for s in m["muxSetting"]:
            raw[pname[m["devicePinID"]]].add(ppname[s["peripheralPinID"]])
    hdr = header_labels(spec["boardviz"])
    avoid = spec.get("avoid", {})
    leds = {x["pin"]: x["name"] for x in spec.get("leds", [])}
    btns = {x["pin"]: x["name"] for x in spec.get("buttons", [])}
    bc = spec.get("backchannel", {})
    bcpins = {bc.get("tx"): "backchannel UART TX", bc.get("rx"): "backchannel UART RX"} if bc else {}
    pins = {}
    for name in sorted(in_pkg):
        base = name.split("/")[0]
        if not re.fullmatch(r"P[ABC]\d+", base):
            continue
        fns = sorted(raw.get(name, ()))
        f = sorted({c for c in (classify(x) for x in fns) if c})
        cls, why = "free", ""
        if any(x.startswith("DEBUGSS.") for x in fns):
            cls, why = "hard", "debug port (SWDIO/SWCLK)"
        elif any(x == "SYSCTL.NRST" for x in fns) or "NRST" in name:
            cls, why = "hard", "reset pin"
        elif base in avoid:
            cls, why = avoid[base]["level"], avoid[base]["why"]
        elif base in bcpins:
            cls, why = "bc", bcpins[base]
        elif base in leds:
            cls, why = "led", "LaunchPad LED: " + leds[base]
        elif base in btns:
            cls, why = "button", "LaunchPad button: " + btns[base]
        elif any(re.search(r"LFX|HFX", x) for x in fns):
            cls, why = "soft", "crystal pins (fitted on some LaunchPad kits)"
        pins[base] = {"hdr": hdr.get(base, ""), "cls": cls, "why": why, "f": [list(x) for x in f]}
        if name != base:
            pins[base]["sc"] = name
    for a in list(avoid) + list(leds) + list(btns) + list(bcpins):
        if a and a not in pins:
            sys.exit(f"{spec['id']}: spec names {a}, which is not a GPIO pin of {spec['package']}")
    db = {k: spec[k] for k in ("id", "name", "device", "device_dir", "package", "sdk", "adc_module", "sysconfig_board", "notes", "sysctl") if k in spec}
    mem = {}
    for p in j["peripherals"].values():
        if re.fullmatch(r"ADC\d", p["name"]) and "SYS_ADC_MEMCTL_DIM" in p.get("attributes", {}):
            mem[p["name"]] = int(p["attributes"]["SYS_ADC_MEMCTL_DIM"])
    db["adc_mem"] = mem
    db.update({"leds": spec.get("leds", []), "buttons": spec.get("buttons", []), "backchannel": bc,
               "source": "TI SysConfig device data " + dev + ", package " + spec["package"] + "; header labels from data/boardviz/" + spec["boardviz"] + ".json",
               "pins": pins})
    out = os.path.join(HERE, "afdb", spec["id"] + ".json")
    json.dump(db, open(out, "w"), indent=0, sort_keys=True, separators=(",", ":"))
    n = sum(1 for p in pins.values() if p["hdr"])
    print(f"{spec['id']}: {len(pins)} pins, {n} on headers, {sum(len(p['f']) for p in pins.values())} functions -> {os.path.relpath(out, REPO)}")

if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("spec", nargs="?")
    ap.add_argument("--all", action="store_true")
    a = ap.parse_args()
    specs = sorted(os.path.join(HERE, "boards", f) for f in os.listdir(os.path.join(HERE, "boards")) if f.endswith(".spec.json")) if a.all else [a.spec]
    for s in specs:
        build(s)
