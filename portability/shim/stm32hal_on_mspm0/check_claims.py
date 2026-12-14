#!/usr/bin/env python3
"""Build-time check: which pins and DMA channels does each feature of the layer claim on a board, and do two features claim the same one?
Reads the layer's own sources (the function that sets a feature up), resolves each IOMUX_PINCM<n> and FR_PINCM_A/B[<n>] to the pin's name with the board's pin table,
prints the claims, and exits 1 when two features claim the same pin or the same DMA channel unless the pair is listed in claims_known.txt with its reason.
That is the check that would have shown the DAC output and the UART receive line on one pin (LP-MSPM0G5187, PA11) before a board did.
  check_claims.py <board>        boards: mspm0g3519, mspm0g5187 (the others have their pins in per-chip macro blocks; the check says so and passes)"""
import os, re, sys
here = os.path.dirname(os.path.abspath(__file__))
board = sys.argv[1] if len(sys.argv) > 1 else sys.exit(__doc__)
if board not in ("mspm0g3519", "mspm0g5187"):
    print(f"check_claims: {board}: no static claims table for this board (its pins are chosen by chip macros); nothing checked"); sys.exit(0)
src = lambda n: open(os.path.join(here, n), errors="replace").read()
tab = src(f"boards/{board}/fr_pincm.h")
pin_of = {}
for port in "AB":
    m = re.search(rf"FR_PINCM_{port}\[32\] = \{{([0-9,]+)\}}", tab)
    for i, v in enumerate(m.group(1).split(",")):
        if int(v): pin_of[int(v)] = f"P{port}{i}"
def func(text, name):   # the body of a top-level function: from its signature to the first line that starts with "}"
    m = re.search(rf"^[A-Za-z_][^\n;]*\b{re.escape(name)}\(.*?\{{\n(.*?)^\}}", text, re.S | re.M)
    return m.group(1) if m else ""
def pins(body):
    out = set()
    for k in re.findall(r"IOMUX_PINCM(\d+)\b(?!_)", body): out.add(pin_of.get(int(k), f"PINCM{k}"))
    for p, n in re.findall(r"FR_PINCM_([AB])\[(\d+)\]", body): out.add(f"P{p}{n}")
    return out
dma = lambda body: set(int(x) for x in re.findall(r"\bdma_start(?:_x)?\(\s*(\d+)\s*,", body))
main = src("stm32_hal_mspm0.c"); uni = src("stm32_hal_unicomm.inc"); extra = src("stm32_hal_extra.c")
g5 = board == "mspm0g5187"
feat = {}
feat["uart.tx_rx"] = (pins(func(main, "HAL_UART_Init")), dma(func(main, "HAL_UART_Transmit_DMA")) | dma(func(main, "HAL_UART_Receive_DMA")))
feat["spi"] = (pins(func(uni if g5 else main, "HAL_SPI_Init")), set())
feat["i2c"] = (pins(func(uni if g5 else main, "HAL_I2C_Init")), set())
feat["pwm"] = (pins(func(main, "tim_pwm_pin")), set())
if g5:
    adc = src("stm32_hal_adc_g5187.inc"); a = re.search(r"adc_map\[12\]\s*=\s*\{(.*?)\};", main, re.S)
    ap = set()
    for ch, port, pin in re.findall(r"\{(\d+),(\d),(\d+)\}", a.group(1) if a else ""): ap.add(f"P{'AB'[int(port)]}{pin}")
    feat["adc"] = (ap, {int(x) for x in re.findall(r"#define FR_ADC_DMACH (\d+)", adc)})
    feat["dac"] = (pins(src("stm32_hal_dac_g5187.inc").split("static uint32_t dac_code")[0]) or {"PA11"}, set())
else:
    a = re.search(r"adc_pa\[4\]\s*=\s*\{([0-9, ]+)\}", main)
    ap = {f"PA{x.strip()}" for x in a.group(1).split(",")} if a else set()
    ap.add("PA15")                                            # fr_adc_use_adc1: the pad DAC0 drives (FR_PINCM_A[15] in HAL_ADC's ADC1 helper)
    feat["adc"] = (ap, set())
    feat["dac"] = (pins(func(extra, "HAL_DAC_ConfigChannel")), set())
m2m = re.search(r"#define FR_M2M_CH (\d+)", main)
feat["dma.mem_to_mem"] = (set(), {int(m2m.group(1))} if m2m else set())
known = []
for l in open(os.path.join(here, "claims_known.txt")):
    l = l.split("#")[0].strip()
    if l: known.append(l.split())
print(f"claims on {board}:")
for f, (p, d) in feat.items(): print(f"  {f:16s} pins {' '.join(sorted(p)) or '-':40s} dma channels {' '.join(map(str, sorted(d))) or '-'}")
bad = 0; names = list(feat)
for i, a in enumerate(names):
    for b in names[i + 1:]:
        for kind, sa, sb in (("pin", feat[a][0], feat[b][0]), ("dma channel", feat[a][1], feat[b][1])):
            for r in sorted(sa & sb, key=str):
                ok = any(k[0] == board and {k[1], k[2]} == {a, b} and k[3] == str(r) for k in known)
                print(f"  {'known ' if ok else 'CLASH '} {kind} {r}: {a} and {b}" + ("" if ok else "  (add a line to claims_known.txt with the reason if this is meant)"))
                bad += not ok
print("check_claims: FAIL" if bad else "check_claims: OK, no unlisted clash")
sys.exit(1 if bad else 0)
