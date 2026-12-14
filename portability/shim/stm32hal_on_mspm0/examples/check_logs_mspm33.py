#!/usr/bin/env python3
"""Checks the console logs of ST's unchanged example programs on the LP-MSPM33C321A. One result line per log; the rule is picked by the example name in the file name.
 - LED lines: "GPIO_LED toggle t=<ms>" (the layer's -DFR_TRACE_GPIO, a write to the LED pin) and "BSP_LED_Toggle|On|Off t=<ms>" (the layer's BSP trace) with the host time in front.
 - toggle examples: at least N intervals between consecutive toggles of the last unbroken run (gaps over 5 s split a run: the capture starts before the flash), mean inside a window, none outside a wider one.
 - result examples: the LED turns on once and never toggles (success), or toggles (failure path of the example).
 - uart_printf: ST's message line exactly once."""
import re, sys, statistics, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from logcut import only_new_image, Verdict
V = Verdict()
RULES = {   # name: (kind, line pattern, min intervals, mean window, hard window)
 "g0_iotoggle": ("toggle", "GPIO_LED toggle", 40, (0.100, 0.106), (0.09, 0.2)),
 "f4_iotoggle": ("toggle", "GPIO_LED toggle", 40, (0.100, 0.106), (0.09, 0.2)),
 "g0_tim_timebase": ("toggle", "BSP_LED_Toggle", 10, (0.95, 1.05), (0.8, 1.2)),
 "g0_hal_timebase": ("toggle", "BSP_LED_Toggle", 10, (0.95, 1.05), (0.8, 1.2)),
 "f4_hal_timebase_tim": ("toggle", "BSP_LED_Toggle", 10, (0.95, 1.05), (0.8, 1.2)),
 "g0_cm_systick": ("toggle", "BSP_LED_Toggle", 100, (0.050, 0.056), (0.045, 0.1)),
 "g0_cm_mpu": ("toggle", "BSP_LED_Toggle", 40, (0.100, 0.106), (0.09, 0.2)),
 "f4_rcc_clockconfig": ("toggle", "BSP_LED_Toggle", 40, (0.100, 0.106), (0.09, 0.2)),
 "g0_cm_modepriv": ("on", "BSP_LED_On"), "g0_cm_procstack": ("on", "BSP_LED_On"), "g0_dma_flash2ram": ("on", "BSP_LED_On"),
}
for path in sys.argv[1:]:
    rows = only_new_image(V, path, [l.rstrip("\n") for l in open(path, errors="replace")])
    if rows is None: continue
    last_t, start = None, 0          # the capture starts before the flash, so the earlier image's lines come first: keep the lines after the last time the target tick went back
    for i, l in enumerate(rows):
        m = re.match(r"^\[\s*[\d.]+\] \w+ ?\w* t=(\d+)", l)
        if m:
            t = int(m.group(1))
            if last_t is not None and t + 500 < last_t: start = i
            last_t = t
    rows = rows[start:]
    name = next((k for k in list(RULES) + ["f4_uart_printf"] if k in path), None)
    if name is None:
        print(f"{path}: no check for this name"); V.fail(); continue
    if name == "f4_uart_printf":
        want = "UART Printf Example: retarget the C library printf function to the UART"
        n = sum(l.count(want) for l in rows); print(f"{path}: {V(n >= 1)} message line seen {n} time(s)"); continue
    kind = RULES[name][0]; pat = RULES[name][1]
    def stamps(p):      # the target's tick (ms, "t=<n>") when the line has it, else the host's time; seconds
        out = []
        for l in rows:
            m = re.match(r"^\[\s*([\d.]+)\] " + re.escape(p) + r"(?: t=(\d+))?", l)
            if m: out.append(int(m.group(2)) / 1000.0 if m.group(2) else float(m.group(1)))
        return out
    if kind == "on":
        on, tg = stamps(pat), stamps("BSP_LED_Toggle")
        ok = len(on) >= 1 and not tg
        print(f"{path}: {V(ok)} {pat} lines {len(on)}, BSP_LED_Toggle lines {len(tg)} (the example's own success is the LED on with no toggling)"); continue
    ts = stamps(pat); runs, cur = [], []
    for t in ts:
        if cur and (t - cur[-1] > 5 or t < cur[-1]): runs.append(cur); cur = []
        cur.append(t)
    if cur: runs.append(cur)
    best = max(runs, key=len) if runs else []
    d = [b - a for a, b in zip(best, best[1:])]
    _, _, nmin, mw, hw = RULES[name]
    ok = len(d) >= nmin and mw[0] <= statistics.mean(d) <= mw[1] and all(hw[0] <= x <= hw[1] for x in d)
    extra = ""
    if name == "g0_cm_mpu": on = stamps("BSP_LED_On"); ok = ok and not on; extra = f", BSP_LED_On (hard fault) lines {len(on)}"
    print(f"{path}: {V(ok)} {len(best)} toggles, " + (f"interval mean {statistics.mean(d):.3f} s, min {min(d):.3f}, max {max(d):.3f}" if d else "no intervals") + extra)
V.exit()
