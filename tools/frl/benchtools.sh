# Sourced by the MSPM0 bench run scripts, after REPO and PROBE are set:
#   BENCH_ZBOARD=lp_mspm0g3519 . "$REPO/tools/frl/benchtools.sh"
# Sets what those scripts read a result from RAM with, and nothing else:
#   OCD      the OpenOCD folder: OCD, else ~/xpack-openocd-0.12.0-7, else the one frl finds, else the older Zephyr toolchain folder
#   CFGARGS  OpenOCD's config arguments for this probe: OCD_CFG, else Zephyr's board file for BENCH_ZBOARD when it is
#            installed, else OpenOCD's own interface/xds110.cfg and target/ti_mspm0.cfg at speed 2500
#   NM       the symbol lister: NM, else TI Arm Clang's tiarmnm, else the older Zephyr one
#   DSLITE   UniFlash's dslite.sh (FRL_DSLITE_SH, else the first UniFlash install found), only when BENCH_DSLITE=1
# Exits the calling script with 2 (UniFlash absent) or 3 (no OpenOCD) and says what to install or set.
if [ "${BENCH_DSLITE:-}" = 1 ]; then
  DSLITE="${FRL_DSLITE_SH:-}"; for f in "${FRL_TI_ROOT:-/Applications/ti}"/uniflash_*/dslite.sh "$HOME"/ti/uniflash_*/dslite.sh; do [ -n "$DSLITE" ] || { [ -e "$f" ] && DSLITE="$f"; }; done
  [ -n "$DSLITE" ] || { echo "Not installed: UniFlash (its dslite.sh flashes the board); get it: https://www.ti.com/tool/UNIFLASH, or set FRL_DSLITE_SH to its dslite.sh"; exit 2; }
fi
OCD="${OCD:-$HOME/xpack-openocd-0.12.0-7}"
if [ ! -x "$OCD/bin/openocd" ]; then
  _ocd="$(python3 "$REPO/tools/frl/toolpath.py" openocd --optional 2>/dev/null)" || true
  [ -n "$_ocd" ] && [ -x "$_ocd" ] && OCD="$(cd "$(dirname "$_ocd")/.." && pwd)"
fi
[ -x "$OCD/bin/openocd" ] || { [ -x "$HOME/zephyr-toolchain/xpack-openocd-0.12.0-7/bin/openocd" ] && OCD="$HOME/zephyr-toolchain/xpack-openocd-0.12.0-7"; }   # older location, last fallback
[ -x "$OCD/bin/openocd" ] || { echo "OpenOCD not found: set OCD to the xPack OpenOCD folder"; exit 3; }
OCD_CFG="${OCD_CFG:-$HOME/zephyrproject/zephyr/boards/ti/$BENCH_ZBOARD/support/openocd.cfg}"
if [ -f "$OCD_CFG" ]; then CFGARGS=(-f "$OCD_CFG" -c "adapter serial $PROBE")
else CFGARGS=(-f interface/xds110.cfg -c "adapter serial $PROBE" -c "adapter speed 2500" -f target/ti_mspm0.cfg); fi
NM="${NM:-}"
if [ -z "$NM" ]; then
  _cc="$(python3 "$REPO/tools/frl/toolpath.py" ticlang --path --optional 2>/dev/null)" || true
  if [ -n "$_cc" ] && [ -x "$_cc/bin/tiarmnm" ]; then NM="$_cc/bin/tiarmnm"; else NM=$HOME/zephyr-toolchain/arm-zephyr-eabi/bin/arm-zephyr-eabi-nm; fi
fi
unset _ocd _cc
