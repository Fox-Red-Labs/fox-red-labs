#!/usr/bin/env python3
"""Check the WS2812 pulse widths the core's output is built to produce against the WS2812B data sheet limits.
Nothing here is measured on a pin: the widths are computed from the slot length the core uses (cores/ti/neopixel.cpp:
NEO_SLOT_CYCLES core cycles, three slots per LED bit, a 1 is high-high-low, a 0 is high-low-low) at the CPU clock.
Data sheet (Worldsemi WS2812B, the copy at cdn-shop.adafruit.com/datasheets/WS2812B.pdf, read 2026-12-05):
T0H 0.4 us +/-150 ns, T1H 0.8 us +/-150 ns, T0L 0.85 us +/-150 ns, T1L 0.45 us +/-150 ns, TH+TL 1.25 us +/-600 ns, reset above 50 us."""
import re, pathlib
core = pathlib.Path(__file__).resolve().parents[2] / "arduino-core-ti" / "mspm0" / "cores" / "ti" / "neopixel.cpp"
slot_cycles = int(re.search(r"#define NEO_SLOT_CYCLES (\d+)", core.read_text()).group(1))
f_cpu_mhz = 32.0
slot = slot_cycles / f_cpu_mhz * 1000      # ns
w = {"T0H": slot, "T0L": 2 * slot, "T1H": 2 * slot, "T1L": slot, "period": 3 * slot}
lim = {"T0H": (400, 150), "T0L": (850, 150), "T1H": (800, 150), "T1L": (450, 150), "period": (1250, 600)}
ok = True
for k, v in w.items():
    nom, tol = lim[k]; inside = abs(v - nom) <= tol; ok &= inside
    print(f"{k:6} {v:8.1f} ns   data sheet {nom} +/- {tol} ns   margin {tol - abs(v - nom):6.1f} ns   {'inside' if inside else 'OUTSIDE'}")
print("slot", slot_cycles, "cycles at", f_cpu_mhz, "MHz =", round(slot, 1), "ns; design only, not measured on a pin")
raise SystemExit(0 if ok else 1)
