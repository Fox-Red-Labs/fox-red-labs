#!/usr/bin/env python3
"""Checks the console logs of ST's three example programs on the board and prints one result line per log.
  check_logs.py <log>...       a name containing st_uart_printf, st_tim_timebase or st_hal_timebase_tim picks the check
 - UART_Printf: the log holds ST's message line exactly (the board prints it once at start, 9600 baud, 8 bits, odd parity)
 - TIM_TimeBase and HAL_TimeBase_TIM: the LED toggles the layer's BSP trace prints come about once a second by the host clock:
   at least 10 intervals, mean within 0.95 to 1.05 s, none outside 0.8 to 1.2 s (host timestamps, a capture of about 14 s)"""
import re, sys, statistics
import os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from logcut import only_new_image, Verdict
V = Verdict()
for path in sys.argv[1:]:
    rows = only_new_image(V, path, [l.rstrip("\n") for l in open(path, errors="replace")])
    if rows is None: continue
    if "st_uart_printf" in path:
        want = "UART Printf Example: retarget the C library printf function to the UART"
        ok = any(l.endswith(want) and l.count(want) == 1 for l in rows)
        print(f"{path}: {V(ok)} message line {'found' if ok else 'not found'}")
    else:
        ts = [float(m.group(1)) for l in rows for m in [re.match(r"^\[\s*([\d.]+)\] BSP_LED_Toggle", l)] if m]
        # the capture starts before the flash, so earlier toggles belong to the previous image: keep the last unbroken run (gaps over 5 s split)
        runs, cur = [], []
        for t in ts:
            if cur and t - cur[-1] > 5: runs.append(cur); cur = []
            cur.append(t)
        if cur: runs.append(cur)
        best = max(runs, key=len) if runs else []
        d = [b - a for a, b in zip(best, best[1:])]
        ok = len(d) >= 10 and 0.95 <= statistics.mean(d) <= 1.05 and all(0.8 <= x <= 1.2 for x in d)
        print(f"{path}: {V(ok)} {len(best)} toggles, " + (f"interval mean {statistics.mean(d):.3f} s, min {min(d):.3f}, max {max(d):.3f}" if d else "no intervals"))
V.exit()
