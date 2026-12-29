#!/bin/bash
# Flashes the side-by-side project to the NUCLEO-G071RB (ST-Link) and to the LP-MSPM0G3507 (frl port --flash), captures each console N times and prints
# the SBS lines side by side with MATCH or NO MATCH for every line that must be equal (sbs_compare.py).
#   run_both.sh --st-console <port> --ti-probe <serial> [--ti-console <port>] [--st-sn <ST-Link serial>] [--runs 3] [--seconds 14]
#               [--project <folder>] [--work <folder>] [--ti-board mspm0g3507] [--dry-run]
#   run_both.sh --compare <st-log> [...] --ti-logs <log> [...]      only compare logs that exist
# --project: the assembled project (assemble.sh's <folder>/project). --work: where logs and builds go (default: beside the project).
# --dry-run: checks every argument, tool and port and prints each command; flashes and captures nothing.
# The TI side flashes only through frl port --flash (probe lock, backup first). Needs both boards wired as WIRING.md says, on USB.
set -uo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"; LAYER="$(cd "$HERE/../.." && pwd)"; REPO="$(cd "$LAYER/../../.." && pwd)"
RUNS=3; SECS=14; TIBOARD=mspm0g3507; DRY=0; PROJECT=""; WORK=""; STCON=""; TIPROBE=""; TICON=""; STSN=""
die() { echo "run_both.sh: $*" >&2; exit 2; }
if [ "${1:-}" = "--compare" ]; then
  shift; ST=(); TI=()
  while [ $# -gt 0 ] && [ "$1" != "--ti-logs" ]; do ST+=("$1"); shift; done
  [ "${1:-}" = "--ti-logs" ] && shift; TI=("$@")
  [ ${#ST[@]} -gt 0 ] && [ ${#TI[@]} -gt 0 ] || die "usage: run_both.sh --compare <st-log>... --ti-logs <log>..."
  exec python3 "$HERE/sbs_compare.py" --st "${ST[@]}" --ti "${TI[@]}"
fi
while [ $# -gt 0 ]; do case "$1" in
  --st-console) STCON="${2:?}"; shift 2;; --ti-probe) TIPROBE="${2:?}"; shift 2;; --ti-console) TICON="${2:?}"; shift 2;;
  --st-sn) STSN="${2:?}"; shift 2;; --runs) RUNS="${2:?}"; shift 2;; --seconds) SECS="${2:?}"; shift 2;; --project) PROJECT="${2:?}"; shift 2;;
  --work) WORK="${2:?}"; shift 2;; --ti-board) TIBOARD="${2:?}"; shift 2;; --dry-run) DRY=1; shift;; *) die "unknown argument $1";; esac; done
[ -n "$STCON" ] || die "--st-console <port> is required (the Nucleo's virtual COM port, /dev/cu.usbmodem... : python3 -m serial.tools.list_ports or ls /dev/cu.usbmodem*)"
[ -n "$TIPROBE" ] || die "--ti-probe <serial> is required (python3 tools/frl/frl.py detect)"
[ -n "$TICON" ] || TICON="/dev/cu.usbmodem${TIPROBE}1"
[[ "$RUNS" =~ ^[1-9][0-9]*$ ]] && [[ "$SECS" =~ ^[1-9][0-9]*$ ]] || die "--runs and --seconds must be positive integers"
PROJECT="${PROJECT:-${SBS_DIR:+$SBS_DIR/project}}"
[ -n "$PROJECT" ] || die "no project: pass --project <folder>/project, or set SBS_DIR to the folder assemble.sh filled"
[ -f "$PROJECT/Makefile" ] && [ -f "$PROJECT/side_by_side.ioc" ] || die "$PROJECT is not an assembled project (run test/side_by_side/assemble.sh)"
WORK="${WORK:-$(dirname "$PROJECT")/runs-$(date +%Y%m%d-%H%M%S)}"
[ "$TIBOARD" = mspm0g3507 ] || echo "note: WIRING.md is written for mspm0g3507; check the pins in the port report for $TIBOARD" >&2
CLI="$(command -v STM32_Programmer_CLI || ls /opt/ST/STM32CubeCLT_*/STM32CubeProgrammer/bin/STM32_Programmer_CLI 2>/dev/null | tail -1)"; [ -x "${CLI:-}" ] || die "STM32_Programmer_CLI not found (STM32CubeCLT)"
GCCBIN="$(dirname "$(command -v arm-none-eabi-gcc || ls /opt/ST/STM32CubeCLT_*/GNU-tools-for-STM32/bin/arm-none-eabi-gcc 2>/dev/null | tail -1)")"; [ -x "$GCCBIN/arm-none-eabi-gcc" ] || die "arm-none-eabi-gcc not found (STM32CubeCLT)"
ST_SN_ARG=(); [ -n "$STSN" ] && ST_SN_ARG=("sn=$STSN")
FLASH_ST=("$CLI" -c port=SWD ${ST_SN_ARG[@]+"${ST_SN_ARG[@]}"} mode=UR -w "$WORK/st/side_by_side.bin" 0x08000000 -v -rst)
FRL=(python3 "$REPO/tools/frl/frl.py" port "$PROJECT" --to "$TIBOARD" --out "$WORK/ti" --flash --probe "$TIPROBE" --console "$TICON" --runs "$RUNS" --seconds "$SECS")
if [ "$DRY" = 1 ]; then
  echo "dry run: arguments, tools and project are fine. Nothing is flashed."
  [ -e "$STCON" ] && echo "ST console $STCON: present" || echo "ST console $STCON: NOT PRESENT (the Nucleo is not on USB, or the port name is wrong)"
  [ -e "$TICON" ] && echo "TI console $TICON: present" || echo "TI console $TICON: NOT PRESENT"
  echo "ST-Link probes the tool sees:"; "$CLI" -l st 2>&1 | grep -E "ST-LINK SN|No ST-Link|Board" | sed 's/\x1b\[[0-9;]*m//g'
  echo "ST build:  make -C $PROJECT -j8 BUILD_DIR=$WORK/st GCC_PATH=$GCCBIN OPT=-O2"
  echo "ST flash:  ${FLASH_ST[*]}"
  echo "ST capture (each run, started before the flash): python3 $LAYER/capture.py $STCON 115200 $WORK/st/console-runN.log   for $SECS s, N = 1..$RUNS"
  echo "TI:        ${FRL[*]}"
  echo "compare:   python3 $HERE/sbs_compare.py --st $WORK/st/console-run{1..$RUNS}.log --ti $WORK/ti/console-run{1..$RUNS}.log"
  exit 0
fi
[ -e "$STCON" ] || die "ST console $STCON does not exist: is the Nucleo on USB?"
STLIST="$("$CLI" -l st 2>&1 || true)"   # read whole: grep -q in a pipe closes it early, and with pipefail the tool's SIGPIPE read as "no probe"
case "$STLIST" in *"ST-LINK SN"*) ;; *) die "no ST-Link found by STM32_Programmer_CLI -l st";; esac
mkdir -p "$WORK/st" || die "cannot create $WORK"
echo "== ST: build"; make -C "$PROJECT" -j8 BUILD_DIR="$WORK/st" GCC_PATH="$GCCBIN" OPT=-O2 > "$WORK/st/make.log" 2>&1 || die "ST build failed, see $WORK/st/make.log"
"$GCCBIN/arm-none-eabi-size" "$WORK/st/side_by_side.elf"
STLOGS=()
for n in $(seq 1 "$RUNS"); do
  log="$WORK/st/console-run$n.log"; rm -f "$log"
  BUSY="$(lsof -t "$STCON" 2>/dev/null | head -1)"; [ -z "$BUSY" ] || die "$STCON is held by process $BUSY; stop it by its PID and run again"
  python3 "$LAYER/capture.py" "$STCON" 115200 "$log" & CAP=$!
  python3 -c "import time; time.sleep(1)"
  echo "== ST: flash and run $n"; "${FLASH_ST[@]}" > "$log.flash" 2>&1; RC=$?
  echo "# flash tool returned. The capture opens before the flash, so the first lines are the image that was on the board before" >> "$log"
  python3 -c "import time; time.sleep($SECS)"
  kill "$CAP" 2>/dev/null; wait "$CAP" 2>/dev/null
  [ "$RC" -eq 0 ] || { echo "ST flash failed (see $log.flash)" >&2; exit 3; }
  STLOGS+=("$log")
done
echo "== TI: frl port --flash"; "${FRL[@]}" || die "frl port failed; its report is $WORK/ti/PORT-REPORT.md"
TILOGS=(); for n in $(seq 1 "$RUNS"); do TILOGS+=("$WORK/ti/console-run$n.log"); done
echo; python3 "$HERE/sbs_compare.py" --st "${STLOGS[@]}" --ti "${TILOGS[@]}" | tee "$WORK/side-by-side.txt"
