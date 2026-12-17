#!/bin/bash
# Flash one built example, then time the named GPIOB bits over the debugger.  check_pins.sh <image.out> <log> <bit> [bit ...]
# Run under the probe lock. Each bit is sampled for 4 s after the flash; the log keeps the segments (level, ms).
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../../.." && pwd)"; IMG="$1"; LOG="$2"; shift 2
python3 "$HERE/../hw_run.py" "$IMG" "$LOG" --secs 2 > /dev/null 2>&1; RC=$?; echo "flash/run rc=$RC" >> "$LOG"
[ "$RC" -eq 0 ] || { echo "hw_run.py failed (rc=$RC), pins not sampled" >&2; exit 1; }
for b in "$@"; do { echo "## PB$b"; python3 "$REPO/ports/arduino-core-ti/bench/sample_led.py" mspm0g3507 PROBE017 B "$b" 4; } >> "$LOG" 2>&1; done
