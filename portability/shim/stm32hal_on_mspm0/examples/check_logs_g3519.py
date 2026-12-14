#!/usr/bin/env python3
"""Checks the console logs of ST's example programs on the LP-MSPM0G3519 and prints one result line per log. The log name picks the check.
The capture starts before the flash, so lines of the previous image can come first: each check uses the last unbroken run of the lines it knows.
 - st_crc_example, st_flash_eraseprogram, st_rtc_calendar: ST turns LED4 on when its own check passes and toggles it when it fails: one BSP_LED_On and no toggle after it
 - st_spi_polling_master: toggles while the program waits for the button, then BSP_LED_Off, one BSP_LED_On and no more toggles
 - st_spi_noloop_control: the same program without the loopback: no BSP_LED_On, at least 3 toggles after the Off (ST's Error_Handler)
 - st_tim_timebase: LED toggles about once a second: at least 10 intervals, mean 0.95 to 1.05 s, none outside 0.8 to 1.2 s
 - st_adc_singleconv_it: the layer's ADC trace (-DFR_TRACE_ADC) prints one line per conversion: at least 3 lines "ADC value=<n> rank=1" with n in 0 to 4095
 - st_iwdg_reset: see the check below"""
import re, sys, statistics, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from logcut import only_new_image, Verdict
V = Verdict()
def t(l):
    m = re.match(r"^\[\s*([\d.]+)\]", l); return float(m.group(1)) if m else None
for path in sys.argv[1:]:
    name = os.path.basename(path)
    if not name.startswith(("st_crc", "st_flash", "st_rtc", "st_spi", "st_tim_timebase", "st_adc_singleconv", "st_iwdg")):
        print(f"{path}: no check for this name"); V.fail(); continue
    rows = only_new_image(V, path, [l.rstrip("\n") for l in open(path, errors="replace")])
    if rows is None: continue
    if name.startswith(("st_crc", "st_flash", "st_rtc")):
        # lines of the previous image come first: look at what follows the last BSP_LED_Init-free start, i.e. the last BSP_LED_On, and at toggles after it
        ons = [i for i, l in enumerate(rows) if "BSP_LED_On" in l]; k = ons[-1] if ons else -1
        tog = sum("BSP_LED_Toggle" in l for l in rows[k + 1:]) if k >= 0 else 0
        ok = k >= 0 and tog == 0
        print(f"{path}: {V(ok)} {len(ons)} BSP_LED_On and {tog} toggles after the last one (ST's own check: LED on is its pass)")
    elif name.startswith("st_spi"):
        offs = [i for i, l in enumerate(rows) if "BSP_LED_Off" in l]; k = offs[-1] if offs else -1
        before = rows[:k] if k >= 0 else rows; tog = 0
        for l in reversed(before):
            if "BSP_LED_Toggle" in l: tog += 1
            elif tog: break
        after = rows[k + 1:] if k >= 0 else []
        on = sum("BSP_LED_On" in l for l in after); ta = sum("BSP_LED_Toggle" in l for l in after)
        ok = (tog >= 5 and k >= 0 and on == 0 and ta >= 3) if "noloop" in name else (tog >= 5 and k >= 0 and on == 1 and ta == 0)
        print(f"{path}: {V(ok)} {tog} toggles waiting for the button, BSP_LED_Off, then {on} BSP_LED_On and {ta} more toggles" + (" (control: the compare must fail)" if "noloop" in name else ""))
    elif name.startswith("st_tim_timebase"):
        ts = [t(l) for l in rows if "BSP_LED_Toggle" in l]; runs, cur = [], []
        for x in ts:
            if cur and x - cur[-1] > 2: runs.append(cur); cur = []
            cur.append(x)
        if cur: runs.append(cur)
        best = runs[-1] if runs else []; d = [b - a for a, b in zip(best, best[1:])]
        ok = len(d) >= 10 and 0.95 <= statistics.mean(d) <= 1.05 and all(0.8 <= x <= 1.2 for x in d)
        print(f"{path}: {V(ok)} {len(best)} toggles" + (f", interval mean {statistics.mean(d):.3f} s, min {min(d):.3f}, max {max(d):.3f}" if d else ""))
    elif name.startswith("st_adc_singleconv"):
        v = [int(m.group(1)) for l in rows for m in [re.search(r"ADC value=(\d+) rank=1", l)] if m]
        ok = len(v) >= 3 and all(0 <= x <= 4095 for x in v)
        print(f"{path}: {V(ok)} {len(v)} conversions" + (f", values {min(v)} to {max(v)}" if v else ""))
    elif name.startswith("st_iwdg"):
        # ST's example: toggles the LED every 990 ms while it refreshes the watchdog; a button press (the layer's script) stops the refresh, the watchdog resets the chip,
        # and the program then turns the LED on, waits 4 s and turns it off: a BSP_LED_On followed 3.9 to 4.1 s later by a BSP_LED_Off proves the reset came from the watchdog
        ev = [(t(l), "On" if "BSP_LED_On" in l else "Off") for l in rows if "BSP_LED_On" in l or "BSP_LED_Off" in l]
        gaps = [b[0] - a[0] for a, b in zip(ev, ev[1:]) if a[1] == "On" and b[1] == "Off"]
        ok = any(3.9 <= g <= 4.1 for g in gaps)
        print(f"{path}: {V(ok)} LED on to LED off gaps after a watchdog reset: " + (", ".join(f"{g:.3f} s" for g in gaps) or "none"))
    else:
        print(f"{path}: no check for this name"); V.fail()
V.exit()
