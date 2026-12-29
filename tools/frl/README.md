# frl: find the board, check the tools, back up, build, flash, verify

The Fox Red Labs first-use tool. It works with no AI assistant: `python3 tools/frl/frl.py detect` lists the probes, `doctor --board <id>` names each missing tool with its version and size, and `./start.sh mspm0l1306 blink --probe <serial>` runs the whole route for the LP-MSPM0L1306 (back up, build TI's blink, flash, read the LED pin). Routes are in `data/routes.json`; error codes in `docs/frl-errors.md`; the full guide in `docs/frl.md`.

Needs Python 3 and TI's tools (installed by you). Never writes the board's boot configuration area. Other boards get `frl identify` and a handoff, not an automatic flash.

To power-cycle a probe's hub port, use `python3 tools/frl/frl.py port-cycle --board <id>` (or `--location <hub> --port <n>`, as `uhubctl` lists them). It refuses a port that `data/recovery.json` records as keeping power, a port recorded as feeding a hub, and, from the live `uhubctl` listing, a port that feeds a hub or that the listing does not show. With `--board` it also refuses a port that holds another board's probe or whose board's probe is listed elsewhere; with `--location` those two checks do not run. A record matches on hub path and port whatever the bus number (`0-1.4.4` and `20-1.4.4` are one port). A listed port with no name (a hung or dropped probe) is cycled.
