#!/bin/bash
# The regression gate after any change to a shared file of the layer: builds every target's self-test and prints one line per target, "PASS|FAIL <target> text=<bytes>".
# Exits non-zero when any build fails. Two builds run at a time; about 3 to 5 minutes on a quiet machine. Builds only: nothing touches a board.
#   check_all_builds.sh [target...]       targets: g3507 g5187 g3519 l2228 l1306 c1104 mspm33 (the self-tests), and busy-<g5187|g3519|l2228> and tires-<g5187|g3519|l2228> (the kick-the-tires
#                                         images, kick.sh); default: all. The pin and DMA claims check (check_claims.py) runs first for g5187 and g3519 and fails the run on an unlisted clash.
#   env: OUT=<folder for the images> (default: a fresh temporary folder, removed at the end), JOBS=<builds at once> (default 2, never more than 2 here)
set -uo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../../.." && pwd)"
ALL="g3507 g5187 g3519 l2228 l1306 c1104 mspm33 busy-g5187 busy-g3519 busy-l2228 tires-g5187 tires-g3519 tires-l2228"
TARGETS=("$@"); [ ${#TARGETS[@]} -eq 0 ] && TARGETS=($ALL)
JOBS="${JOBS:-2}"; [ "$JOBS" -gt 2 ] && JOBS=2
if [ -n "${OUT:-}" ]; then KEEP=1; else OUT="$(mktemp -d "${TMPDIR:-/tmp}/fr-check-all.XXXXXX")"; KEEP=""; fi
mkdir -p "$OUT"; export OUT
# toolpaths.sh ends its caller with exit 2 when it cannot find the SDK or the compiler, so try it in a subshell first and say why the gate cannot run
# (FRL_MSPM0_SDK and FRL_TICLANG name the folders when they are not under the TI install folder).
TP_ERR="$OUT/toolpaths.err"
( . "$REPO/tools/frl/toolpaths.sh" ) > /dev/null 2> "$TP_ERR" || { echo "check_all_builds: the SDK or the compiler was not found (tools/frl/toolpaths.sh exited with status $?): $(tail -3 "$TP_ERR" | tr '\n' ' ')" >&2; exit 2; }
. "$REPO/tools/frl/toolpaths.sh" > /dev/null
TS="${TIARMSIZE:-$CC/bin/tiarmsize}"      # the compiler folder toolpaths resolved; TIARMSIZE names another tiarmsize
[ -x "$TS" ] || { echo "check_all_builds: no tiarmsize at $TS (set TIARMSIZE, or FRL_TICLANG to the compiler folder)" >&2; exit 2; }

one() {  # target: build its self-test; writes $OUT/result.<target> ("PASS <t> text=N" or "FAIL <t> ...") and $OUT/log.<target>
  local t="$1" name="chk_$1" board syscfg src extra=() flags=() log="$OUT/log.$1"
  case "$t" in
    g3507)  board=mspm0g3507; syscfg="$HERE/test/selftest.syscfg"; src="$HERE/test/selftest.c";;
    g5187)  board=mspm0g5187; syscfg="$HERE/boards/mspm0g5187/selftest.syscfg"; src="$HERE/test/selftest.c";;
    g3519)  board=mspm0g3519; syscfg="$HERE/boards/mspm0g3519/selftest.syscfg"; src="$HERE/test/selftest.c";;
    l2228)  board=mspm0l2228; syscfg="$HERE/boards/mspm0l2228/selftest.syscfg"; src="$HERE/test/selftest.c";;
    l1306)  board=mspm0l1306; syscfg="$HERE/boards/mspm0l1306/selftest.syscfg"; src="$HERE/test/small/selftest_small.c"; extra=(FR_STACK=512);;
    c1104)  board=mspm0c1104; syscfg="$HERE/boards/mspm0c1104/selftest.syscfg"; src="$HERE/test/small/selftest_small.c"; extra=(FR_STACK=312);;
    mspm33) board=mspm33c321a; syscfg="$HERE/boards/mspm33c321a/selftest.syscfg"; src="$HERE/test/selftest_mspm33.c";;
    busy-g5187|busy-g3519|busy-l2228|tires-g5187|tires-g3519|tires-l2228)
      local b="${t#*-}"; board="mspm0$b"; syscfg="$HERE/boards/$board/selftest.syscfg"; flags=(-DFR_SPI_INTERNAL_LOOPBACK)
      case "$t" in busy-*) src="$HERE/test/system_busy.c";; *) src="$HERE/test/kick_tires.c"; extra=(FR_STACK=1024);; esac;;
    *) echo "FAIL $t unknown target" > "$OUT/result.$t"; return;;
  esac
  if env BOARD="$board" ${extra[@]+"${extra[@]}"} "$HERE/build.sh" "$name" "$syscfg" "$src" -DUSE_HAL_DRIVER ${flags[@]+"${flags[@]}"} > "$log" 2>&1 < /dev/null && [ -s "$OUT/$name/$name.out" ]; then
    # link-order guard: SysTick_Handler must not be the startup file's default handler (two weak definitions; the one linked first wins, and HAL_Delay then hangs)
    local nm="${TS%tiarmsize}tiarmnm" st df; st="$("$nm" "$OUT/$name/$name.out" | awk '$3=="SysTick_Handler"{print $1}')"; df="$("$nm" "$OUT/$name/$name.out" | awk '$3=="Default_Handler"{print $1}')"
    if [ -z "$st" ] || [ "$st" = "$df" ]; then echo "FAIL $t SysTick_Handler is the default handler (link order); HAL_IncTick is not linked" > "$OUT/result.$t"; return; fi
    local text; text="$("$TS" "$OUT/$name/$name.out" 2>/dev/null | awk 'NR==2{print $1}')"
    [ -n "$text" ] || { echo "FAIL $t tiarmsize printed no size for the image" > "$OUT/result.$t"; return; }
    echo "PASS $t text=$text" > "$OUT/result.$t"
  else
    echo "FAIL $t $(grep -m1 -E 'error|FAILED|not found' "$log" | cut -c1-140)" > "$OUT/result.$t"
  fi
}

CLAIMS_BAD=0
for b in g5187 g3519; do case " ${TARGETS[*]} " in *" $b "*|*" busy-$b "*) python3 "$HERE/check_claims.py" "mspm0$b" > "$OUT/claims.$b" 2>&1 || { CLAIMS_BAD=1; echo "FAIL claims $b: $(grep CLASH "$OUT/claims.$b" | head -2 | tr '\n' ' ')"; };; esac; done
n=0
for t in "${TARGETS[@]}"; do
  one "$t" &
  n=$((n+1)); if [ $((n % JOBS)) -eq 0 ]; then wait; fi
done
wait
BAD=0
for t in "${TARGETS[@]}"; do cat "$OUT/result.$t"; case "$(cut -c1-4 "$OUT/result.$t")" in PASS) ;; *) BAD=1;; esac; done
[ "$CLAIMS_BAD" -eq 1 ] && BAD=1
[ "$BAD" -eq 0 ] && echo "all ${#TARGETS[@]} targets build" || echo "BUILD FAILURES: logs in $OUT/log.<target>" >&2
[ -z "$KEEP" ] && [ "$BAD" -eq 0 ] && rm -rf "$OUT"
exit $BAD
