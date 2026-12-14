#!/usr/bin/env python3
"""Checks the console logs of the I2C and SPI runs on the LP-MSPM0G5187 and prints one result line per log.
  check_logs_unicomm.py <log>...      the log name picks the check
 - st_spi_polling_master: ST's SPI_FullDuplex_ComPolling_Master (its SPI block in internal loopback, the layer's button script): at least 5 BSP_LED_Toggle lines
   while the program waits for the button, then one BSP_LED_Off and one BSP_LED_On and no more toggles (ST's code compared the bytes it sent with the bytes it got and turned LED4 on)
 - st_spi_noloop_control: the same program without the loopback: the toggles and the Off line, then NO BSP_LED_On and at least 3 more toggles (the compare fails and ST's Error_Handler blinks the LED)
 - st_i2c_polling_master: ST's I2C_TwoBoards_ComPolling as master: at least 20 "I2C TX addr=0x30F" lines, every one status=1 with the same non-zero error (no acknowledge),
   spread over at least 1 s, none with status=0 (nothing sits at that address)
 - selftest_unicomm: the self-test's first complete boot (check_selftest.py's rule): counts of PASS, FAIL and SKIP, and the I2C and SPI rows by name"""
import re, sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from logcut import only_new_image, Verdict
V = Verdict()
for path in sys.argv[1:]:
    rows = [l.rstrip("\n") for l in open(path, errors="replace")]
    base = os.path.basename(path)
    if not ("adc_pull_probe" in base and base.endswith(".dump")) and "selftest" not in base:      # the dump and the self-test log are judged by their own structure
        rows = only_new_image(V, path, rows, allow_empty=base.startswith("st_adc_multichannel"))
        if rows is None: continue
    def t(l):
        m = re.match(r"^\[\s*([\d.]+)\]", l)
        return float(m.group(1)) if m else None
    name = os.path.basename(path)
    if "st_spi" in name:
        # the capture starts before the flash, so lines of the previous image come first: take the last BSP_LED_Off, and the toggles before it
        offs = [i for i, l in enumerate(rows) if "BSP_LED_Off" in l]
        k = offs[-1] if offs else -1
        before = rows[:k] if k >= 0 else rows
        tog = 0
        for l in reversed(before):                      # the toggles right before it are the wait for the button
            if "BSP_LED_Toggle" in l: tog += 1
            elif tog: break
        after = rows[k + 1:] if k >= 0 else []
        on = sum("BSP_LED_On" in l for l in after); tog_after = sum("BSP_LED_Toggle" in l for l in after)
        if "noloop" in name: ok = tog >= 5 and k >= 0 and on == 0 and tog_after >= 3     # ST's Error_Handler blinks the LED
        else: ok = tog >= 5 and k >= 0 and on == 1 and tog_after == 0
        print(f"{path}: {V(ok)} {tog} toggles waiting for the button, then BSP_LED_Off, then {on} BSP_LED_On and {tog_after} more toggles" + (" (control: the compare must fail, ST's Error_Handler blinks)" if "noloop" in name else ""))
    elif "st_i2c" in name:
        L = [(t(l), l) for l in rows if "I2C TX addr=0x30F" in l]
        st1 = [x for x in L if "status=1 " in x[1]]; st0 = [x for x in L if "status=0 " in x[1]]
        errs = {re.search(r"err=(\d+)", x[1]).group(1) for x in st1}
        span = (L[-1][0] - L[0][0]) if len(L) > 1 else 0
        ok = len(L) >= 20 and len(st1) == len(L) and not st0 and len(errs) == 1 and errs != {"0"} and span >= 1
        print(f"{path}: {V(ok)} {len(L)} master transmits to 0x30F, {len(st1)} returned status 1 with error {','.join(sorted(errs)) or 'none'}, {len(st0)} returned OK, over {span:.1f} s")
    elif name.startswith(("st_adc_awd", "st_adc_timer_dma", "st_adc_multichannel", "ll_adc")):
        # the capture starts about 1 s before the flash and the old image keeps printing until the flash starts: the image under test is what the log shows from the
        # flash's own time on (the .flash file says "in X s"; the new image's lines come at or after X + 0.5 s on the log's clock)
        try: X = float(re.search(r" in ([\d.]+) s", open(path + ".flash", errors="replace").read()).group(1))
        except Exception: X = 0.0
        seg = [l for l in rows if (t(l) or 0) >= X + 0.5]
        led = [(t(l), "On" if "BSP_LED_On" in l else "Off") for l in seg if re.search(r"BSP_LED_(On|Off)", l)]
        ons = [x[0] for x in led if x[1] == "On"]; offs = [x[0] for x in led if x[1] == "Off"]
        gaps = lambda a: [round(b - c, 2) for b, c in zip(a[1:], a[:-1])]
        if name.startswith("st_adc_awd_float"):
            ok = len(offs) >= 1      # the pin floats: the example ran (its start line); whether the floating reading leaves ST's window 511 to 2559 is not a pass condition (it did in 3 of 3 runs on 2026-12-08)
            print(f"{path}: {V(ok)} ST's ADC_AnalogWatchdog, pin floating: {len(offs)} BSP_LED_Off and {len(ons)} BSP_LED_On lines (a floating pin may read inside or outside ST's window; the example ran when it printed its start line)")
        elif name.startswith("st_adc_awd"):
            g = gaps(ons)
            ok = len(offs) == 1 and len(ons) >= 3 and all(2.8 <= x <= 3.2 for x in g)
            print(f"{path}: {V(ok)} ST's ADC_AnalogWatchdog, pin held {'high' if 'up' in name else 'low'}: {len(offs)} BSP_LED_Off (the start), then {len(ons)} BSP_LED_On, one per scripted press, gaps {g[:4]} s (the watchdog callback set ST's flag again after each press)")
        elif name.startswith("st_adc_timer_dma"):
            g = gaps(offs); alt = all(a[1] != b[1] for a, b in zip(led[1:], led[:-1]))
            ok = len(led) >= 20 and alt and g and 0.085 <= sum(g) / len(g) <= 0.098
            print(f"{path}: {V(ok)} ST's ADC_SingleConversion_TriggerTimer_DMA: {len(led)} LED lines alternating Off (half-transfer callback) and On (transfer-complete callback), {len(g)} Off-to-Off gaps averaging {1000 * sum(g) / len(g) if g else 0:.0f} ms (ST's own timer set-up is for a 56 MHz chip: 700 Hz, 64 samples, 91 ms per pair expected; 160 ms was the layer's old, unscaled 400 Hz)")
        elif name.startswith("st_adc_multichannel"):
            if seg: V.fail()
            print(f"{path}: {'EXPECTED-STOP' if not seg else 'UNEXPECTED'} ST's ADC_MultiChannelSingleConversion: {len(seg)} console lines after the flash (it stops in ST's Error_Handler at its ADC set-up before the console is open: ADC_CHANNEL_VREFINT has no input; builds only)")
        else:
            vals = [int(m.group(1)) for l in seg for m in [re.search(r"LL ADC value=(\d+)", l)] if m]; ts = [t(l) for l in seg if "LL ADC value=" in l]; g = gaps(ts)
            ok = len(vals) >= 3 and all(0 <= v <= 4095 for v in vals) and all(2.8 <= x <= 3.2 for x in g)
            print(f"{path}: {V(ok)} ST's LL ADC_SingleConversion_TriggerSW_Init: {len(vals)} conversions, one per scripted press, gaps {g[:3]} s, values {min(vals) if vals else '-'} to {max(vals) if vals else '-'} of 4095")
    elif name.startswith("st_adc"):
        # ST's ADC_SingleConversion_TriggerSW_IT: per scripted press the layer's trace shows BSP_LED_Off, then the conversion value, then BSP_LED_On
        seq = [l for l in rows if re.search(r"BSP_LED_(On|Off)|ADC value=", l)]
        vals = [int(m.group(1)) for l in rows for m in [re.search(r"ADC value=(\d+)", l)] if m]
        trip = sum(1 for i in range(len(seq) - 2) if "BSP_LED_Off" in seq[i] and "ADC value=" in seq[i + 1] and "BSP_LED_On" in seq[i + 2])
        ok = trip >= 3 and len(vals) >= 3 and all(0 <= v <= 4095 for v in vals)
        print(f"{path}: {V(ok)} {trip} presses each with Off, a conversion and On; values {min(vals) if vals else '-'} to {max(vals) if vals else '-'} (0 to 4095 allowed)")
    elif "adc_pull_probe" in name and name.endswith(".dump"):
        w = []
        for l in rows:
            m = re.match(r"0x[0-9a-f]+: (.*)", l)
            if m: w += [int(x, 16) for x in m.group(1).split()]
        if len(w) < 162 or w[0] != 0xADC0D0E5: print(f"{path}: FAIL structure not complete"); V.fail(); continue
        up, dn, mean, mn, mx = w[98:130], w[130:162], w[2:34], w[34:66], w[66:98]
        free = [4, 5, 7, 9, 10, 11, 14, 15, 16, 17, 18]          # header-pin chip channels with nothing on the board loading the pin
        ok = all(up[c] > 3500 and dn[c] < 500 for c in free) and mx[29] - mn[29] < 20 and 500 < mean[29] < 1200
        print(f"{path}: {V(ok)} " + " ".join(f"ch{c}:{up[c]}/{dn[c]}" for c in free) + f" (pull-up/pull-down codes); ch2 {up[2]}/{dn[2]}; temperature channel 29 mean {mean[29]} min {mn[29]} max {mx[29]}")
    elif "selftest" in name:
        import subprocess
        pr = subprocess.run([sys.executable, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "check_selftest.py"), path], capture_output=True, text=True)
        out = pr.stdout.strip()
        if pr.returncode: V.fail()
        want = [r for r in rows if re.search(r"T(7|8|20|21|22|23) (spi|i2c)|T(24|25|26|27|28|29|30|31|32|33|34) adc", r)]
        print(out)
        for r in want: print("   " + re.sub(r"^\[\s*[\d.]+\]\s*", "", r)[:150])
    else:
        print(f"{path}: no check for this name"); V.fail()
V.exit()
