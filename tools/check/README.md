# How do I prove a LaunchPad kit's LED is blinking without looking at it?

Run `python3 tools/check/blink.py --board <id> --probe <serial>` from the repository root. It samples the chip's GPIO output registers through the XDS110 probe for three seconds and prints PASS when an LED pin that is enabled as an output changes state. It reads only: nothing on the board changes and the program keeps running.

Why it exists: an AI assistant has no eyes, and neither does a report. This is the check the assistant runs after a blink job, the lines a reader pastes into the "I built it" form, and the check our own runs use. A camera over the bench is a nice extra for a person, never a requirement.

| Board id | Pins sampled | Status |
|---|---|---|
| `mspm0l1306` | PA0 (LED1), PA27, PA26, PA13 (RGB) | Ran on this bench 2026-10-13 |
| `mspm0g3507` | PA0 (LED1), PB22, PB26, PB27 (RGB) | Pins from TI's blink example; not run yet |
| `mspm0g3519` | PB22, PB26, PB27 | Ran 2026-10-13: FAIL on TI's shipped image, which drives none of these pins; PASS on a blink image built for it (PB27 toggled); the single LED1 is not in the table yet |
| `mspm0c1104` | PA22 | Pins from TI's blink example; not run yet |
| `mspm0g5187` | PB13, PA17, PA24 | Ran 2026-10-13, PASS on TI's factory image (PA24 toggled) |

Needs xPack OpenOCD (set `OCD` to its folder or have `openocd` on your PATH) and the board on a probe. Probe serials: `/Applications/ti/ccs2101/ccs/ccs_base/common/uscif/xds110/xdsdfu -e`. Boards outside the MSPM0 family are not covered yet.

Exit codes: 0 PASS, 1 FAIL (no pin toggled), 2 could not read (probe missing, OpenOCD missing or silent).
