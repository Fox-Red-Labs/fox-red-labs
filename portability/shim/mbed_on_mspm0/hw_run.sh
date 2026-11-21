#!/bin/bash
# Flash one built program on the LP-MSPM0G3507 and run its check. Run under the probe lock:
#   python3 tools/frl/lock.py exec --serial MG350001 -- portability/shim/mbed_on_mspm0/hw_run.sh <out dir> <name>
# Writes logs/<name>.log. The checks are listed in the case below; nothing here erases the chip or touches NONMAIN.
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; ROOT="$HERE/../../.."; BENCH="$ROOT/ports/arduino-core-ti/bench"
OUTD="$1"; NAME="$2"; IMG="$OUTD/$NAME/$NAME.out"; LOG="$HERE/logs/$NAME.log"
PROBE=MG350001; PORT=/dev/cu.usbmodemMG3500011; BOARD=mspm0g3507
CAP=$(mktemp); BAUD=9600; SECS=20; TEXT=""; TEXTAT=0; LED=""; PULSE=""; RESET=""
case "$NAME" in
  blinky)              LED="A 0" ;;
  blinky_baremetal)    LED="A 0" ;;
  digitalout)          LED="A 0" ;;
  digitalin)           SECS=70; PULSE="2" ;;
  interruptin)         SECS=50; PULSE="3" ;;
  ticker)              LED="B 26"; RESET=1 ;;
  timeout)             LED="B 26"; RESET=1 ;;
  timer)               RESET=1 ;;
  pwmout)              ;;
  busout)              LED="B 26" ;;
  analogin)            ;;
  bufferedserial_echo) TEXT='hello mbed\r\n'; TEXTAT=48 ;;
  serial_ledcontrol)   TEXT='uuuu'; TEXTAT=48 ;;
esac
{
  echo "== $(date -u +%FT%TZ) $NAME"
  python3 "$ROOT/tools/preflight_image.py" $BOARD "$IMG" 2>&1 | tail -1
  CHAT=""
  if [ -z "$TEXT" ]; then python3 "$BENCH/serial_chat.py" $PORT $((SECS+50)) --baud $BAUD > "$CAP" & CHAT=$!; fi
  python3 "$ROOT/tools/frl/frl.py" flash --board $BOARD --image "$IMG" --probe $PROBE 2>&1 | tail -3
  python3 "$ROOT/tools/frl/frl.py" verify-image --board $BOARD --image "$IMG" --probe $PROBE 2>&1 | tail -1
  if [ -n "$RESET" ]; then python3 -c "
import sys,json; sys.path.insert(0,'$ROOT/tools/frl'); import target
b=json.load(open('$ROOT/data/routes.json'))['boards']['$BOARD']; target.run(b,'$PROBE',['reset run'],timeout=60,halt_ok=False)"; echo "reset run sent"; fi
  if [ -n "$LED" ]; then echo "LED sample $LED, 10 s"; python3 "$BENCH/sample_led.py" $BOARD $PROBE $LED 10; fi
  if [ -n "$PULSE" ]; then sleep 4; python3 "$HERE/bench/pulse_pb21.py" $BOARD $PROBE $PULSE 1.5; fi
  if [ "$NAME" = pwmout ]; then
    echo "TIMG6 LOAD, CC0 (a 4 s period at 50% is 65303 and 32652 here), counter twice 300 ms apart (the timer clock is 16326 Hz, so about 4900 counts apart), CCACT (0x401: output high at zero, low at the compare match)"
    python3 "$HERE/bench/dbg.py" $BOARD $PROBE 'mdw 0x40869808 1' 'mdw 0x40869810 1' 'sleep 500' 'mdw 0x40869800 1' 'sleep 300' 'mdw 0x40869800 1' 'mdw 0x40869870 1' 'mdw 0x404280E4 1'
  fi
  if [ "$NAME" = analogin ]; then
    echo "TIMG8 LOAD and CC1 (PB7 = D3; 20 ms period is LOAD 63999; CC1 = pulse ticks at 3.2 MHz, pulse 1 ms + 1 ms * A0 reading, so 3200 plus 3200 * reading; the debug connection resets the chip first)"
    python3 "$HERE/bench/dbg.py" $BOARD $PROBE 'mdw 0x40091808 1' 'mdw 0x40091814 1'
  fi
  if [ "$NAME" = busout ]; then echo "LED sample A 0, 10 s"; python3 "$BENCH/sample_led.py" $BOARD $PROBE A 0 10; fi
  if [ -n "$TEXT" ]; then python3 "$BENCH/serial_chat.py" $PORT 16 --baud $BAUD --text "$TEXT" --text-at 8 --reset $BOARD $PROBE > "$CAP"; fi
  if [ "$NAME" = serial_ledcontrol ]; then
    echo "TIMG8 LOAD and CC1 after four u (PA0 = LED1, 20 ms period is LOAD 63999). The debug connection resets the chip, so this read shows the start-up value (CC1 = 0), not the value after the four u"
    python3 "$HERE/bench/dbg.py" $BOARD $PROBE 'mdw 0x40091808 1' 'mdw 0x40091814 1'
  fi
  [ -n "$CHAT" ] && wait $CHAT
  echo "--- serial capture ($BAUD baud; repeated lines counted; bytes outside ASCII shown as ?; the first bytes can be the previous image's tail)"; LC_ALL=C tr -c '\11\12\15\40-\176' '?' < "$CAP" | tr -d '\r' | uniq -c | head -${LOGLINES:-24}
} 2>&1 | sed -e "s#$HOME#~#g" -e 's#/private/tmp/[^ ]*/#/#g' | tee "$LOG"
rm -f "$CAP"
