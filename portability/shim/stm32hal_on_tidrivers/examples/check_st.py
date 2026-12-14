#!/usr/bin/env python3
"""Checks the console logs of ST's examples on the LP-EM-CC2755P10, one result line per log. The log name picks the check.
  check_st.py <log>...
 st_gpio_iotoggle  (built with -DFR_TRACE_GPIO): the layer prints "GPIO_Toggle PA5 read=<level> t=<tick ms>" after each HAL_GPIO_TogglePin, the level read back from the pad.
                   Pass: the last unbroken run has at least 20 lines, the level alternates every line, the ticks are 100 ms apart on average (95 to 105) and none is outside 90 to 130.
 st_tim_timebase   (-DFR_TRACE_BSP): BSP_LED_Toggle lines about once a second by the host clock: at least 10 intervals, mean 0.95 to 1.05 s, none outside 0.8 to 1.2 s.
 st_crc_example    (-DFR_TRACE_BSP): one BSP_LED_On line (ST's compare of the CRC passed) and no BSP_LED_Toggle line after it (the error handler toggles).
 st_uart_printf    (9600 baud, 8 bits, odd parity) The log is cut into boots: lines more than 0.5 s of host time apart start a new boot. The flash tool resets the chip
                   once after programming, so 1 or 2 boots are expected; 3 or more is a reset loop. Pass: at most 2 boots, and each boot holds ST's message line exactly once."""
import re, sys, statistics
for path in sys.argv[1:]:
    rows = [l.rstrip("\n") for l in open(path, errors="replace")]
    def runs(pat, gap):
        out, cur = [], []
        for l in rows:
            m = re.match(pat, l)
            if not m: continue
            v = float(m.group(1))
            if cur and v - cur[-1][0] > gap: out.append(cur); cur = []
            cur.append((v, l))
        if cur: out.append(cur)
        return max(out, key=len) if out else []
    if "st_gpio_iotoggle" in path:
        best = [(float(re.search(r"t=(\d+)", l).group(1)), int(re.search(r"read=(\d)", l).group(1))) for l in rows if l.split("] ", 1)[-1].startswith("GPIO_Toggle PA5")]
        # keep the last unbroken run (a gap over 300 ms splits: a reset)
        run = []
        for t, v in best:
            if run and t - run[-1][0] > 300: run = []
            run.append((t, v))
        d = [b[0] - a[0] for a, b in zip(run, run[1:])]
        alt = all(a[1] != b[1] for a, b in zip(run, run[1:]))
        ok = len(run) >= 20 and alt and 95 <= statistics.mean(d) <= 105 and all(90 <= x <= 130 for x in d)
        print(f"{path}: {'PASS' if ok else 'FAIL'} {len(run)} toggles, level alternates {alt}, interval mean {statistics.mean(d):.1f} ms, min {min(d):.0f}, max {max(d):.0f}" if d else f"{path}: FAIL no toggles")
    elif "st_tim_timebase" in path:
        best = runs(r"^\[\s*([\d.]+)\] BSP_LED_Toggle", 5)
        ts = [t for t, _ in best]; d = [b - a for a, b in zip(ts, ts[1:])]
        ok = len(d) >= 10 and 0.95 <= statistics.mean(d) <= 1.05 and all(0.8 <= x <= 1.2 for x in d)
        print(f"{path}: {'PASS' if ok else 'FAIL'} {len(ts)} toggles, " + (f"interval mean {statistics.mean(d):.3f} s, min {min(d):.3f}, max {max(d):.3f}" if d else "no intervals"))
    elif "st_crc_example" in path:
        on = [i for i, l in enumerate(rows) if "BSP_LED_On" in l]
        tg = [i for i, l in enumerate(rows) if "BSP_LED_Toggle" in l and on and i > on[-1]]
        ok = len(on) >= 1 and not tg
        print(f"{path}: {'PASS' if ok else 'FAIL'} BSP_LED_On lines {len(on)}, toggles after it {len(tg)}")
    elif "st_uart_printf" in path:
        want = "UART Printf Example: retarget the C library printf function to the UART"
        boots, last = [], None
        for l in rows:
            m = re.match(r"^\[\s*([\d.]+)\] ?(.*)", l)
            if not m:
                if boots: boots[-1].append(l)                  # the capture splits a line at a carriage return: the rest belongs to the same boot
                continue
            t = float(m.group(1))
            if last is None or t - last > 0.5: boots.append([])
            boots[-1].append(m.group(2)); last = t
        per = [sum(1 for x in b if want in x) for b in boots]
        ok = 1 <= len(boots) <= 2 and all(n == 1 for n in per)
        print(f"{path}: {'PASS' if ok else 'FAIL'} {len(boots)} boot(s), message line per boot {per}")
    else:
        print(f"{path}: no check for this name")
