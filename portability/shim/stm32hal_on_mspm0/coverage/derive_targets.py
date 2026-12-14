#!/usr/bin/env python3
"""Fills the `peripherals` block of targets.json from each device's own header (nothing by hand):
the preprocessed device header lists every `<instance>_BASE` the chip has; instances are grouped by class
(GPIO, UART, SPI, I2C, ADC, TIMG, TIMA, DMA, ...), and the layer's FR_HAS_* switches follow from the groups.

  python3 derive_targets.py            rewrites targets.json in place (only the `peripherals` and `fr_has` keys)
"""
import json, os, re, subprocess, sys, tempfile, collections

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, "..", "..", "..", ".."))
TJ = os.path.join(HERE, "targets.json")

def tp(kind):
    r = subprocess.run([sys.executable, os.path.join(REPO, "tools", "frl", "toolpath.py"), kind, "--path"], capture_output=True, text=True)
    if r.returncode or not r.stdout.strip(): sys.exit(f"derive_targets: toolpath {kind} failed (status {r.returncode}): {r.stderr.strip()[:200]}")
    return r.stdout.strip()

def classify(inst):
    if re.match(r"^I2[CS]\d", inst): return inst[:3]
    m = re.match(r"^([A-Z]+)", inst)
    c = m.group(1) if m else inst
    return "GPIO" if c.startswith("GPIO") else c

def instances(t, sdk, cc):
    src = tempfile.NamedTemporaryFile("w", suffix=".c", delete=False); src.write("#include <ti/devices/msp/msp.h>\n"); src.close()
    cmd = [cc + "/bin/tiarmclang", *t["arch"], "-D" + t["device_define"], "-dM", "-E", src.name, "-I" + sdk + "/source"]
    r = subprocess.run(cmd, capture_output=True, text=True)
    os.unlink(src.name)
    if r.returncode: sys.exit(f"derive_targets: the preprocessor failed for {t['device_define']} (status {r.returncode}): {r.stderr.strip()[:300]}")
    out = r.stdout
    names = sorted({m.group(1) for m in re.finditer(r"^#define ([A-Z][A-Z0-9_]*?)_BASE(?:_S)? ", out, re.M) if not m.group(0).endswith("_S ")})
    names = [n for n in names if not n.endswith(("_S", "_NS"))]
    # every MSPM0 and MSPM33 part has GPIOA; an empty or GPIO-less answer means the header was not read, not that the chip has no peripherals
    if not any(n.startswith("GPIO") for n in names): sys.exit(f"derive_targets: no GPIO instance found for {t['device_define']}; the device header was not read")
    return names

def main():
    data = json.load(open(TJ))
    cc = tp("ticlang")
    for name, t in data["targets"].items():
        if t.get("sdk") not in ("mspm0_sdk", "mspm33_sdk"): continue
        sdk = tp(t["sdk"])
        inst = instances(t, sdk, cc)
        groups = collections.defaultdict(list)
        for i in inst: groups[classify(i)].append(i)
        t["peripherals"] = {k: v for k, v in sorted(groups.items())}
        has = lambda *ks: any(k in groups for k in ks)
        # UNICOMM chips (G518x, MSPM33) put I2C and SPI in UNICOMM blocks: the instance names are UC0..UCn
        t["fr_has"] = {"FR_HAS_I2C": int(has("I2C", "UC")), "FR_HAS_SPI": int(has("SPI", "UC")), "FR_HAS_UART": int(has("UART", "UC")),
                       "FR_HAS_ADC": int(has("ADC", "HSADC")), "FR_HAS_DMA": int(has("DMA")), "FR_HAS_TIMER": int(has("TIMG", "TIMA", "TIMB")),
                       "FR_HAS_GPIOB": int("GPIOB" in inst), "FR_HAS_RTC": int(has("RTC")), "FR_HAS_CAN": int(has("MCAN", "CANFD")),
                       "FR_HAS_COMP": int(has("COMP")), "FR_HAS_DAC": int(has("DAC")), "FR_HAS_OPA": int(has("OPA")), "FR_HAS_I2S": int(has("I2S"))}
        print(name, {k: len(v) for k, v in groups.items()})
    tmp = TJ + ".tmp"   # written whole, then renamed: a failed run never leaves a half-written targets.json
    with open(tmp, "w") as f: json.dump(data, f, indent=1); f.write("\n")
    os.replace(tmp, TJ)

if __name__ == "__main__":
    main()
