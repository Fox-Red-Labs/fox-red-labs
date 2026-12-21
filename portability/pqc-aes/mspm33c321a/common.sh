# Sourced by build_pqc.sh and build_aes.sh. Sets SDK, CC (TI Arm Clang folder), SYSCFG (SysConfig command), REPO, HERE, and
# defines gen <dir> <mhz>: SysConfig output for the 32 MHz (SYSOSC, TI's driverlib/empty) or 160 MHz (SYSPLL, TI's
# sysctl_mclk_syspll) clock setup, or "aes" for TI's aesadv_ecb_256_encrypt (32 MHz SYSOSC, the AES row's setup), plus the example's linker file with the stack set to $STACK bytes (default 8192).
# Tools are found the way frl finds them; FRL_MSPM33_SDK, FRL_SYSCONFIG and FRL_TICLANG choose.
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"; REPO="$(cd "$HERE/../../.." && pwd)"
TOOLPATHS_FAMILY=mspm33-cc; . "$REPO/tools/frl/toolpaths.sh"    # sets SDK and CC, or exits 2 with what to install
SYSCFG="$(python3 "$REPO/tools/frl/toolpath.py" sysconfig)" || exit 2
EX="$SDK/examples/nortos/LP_MSPM33C321A"
gen() {
  local d="$1" mhz="$2" ex syscfg
  case "$mhz" in aes) ex="$EX/driverlib/aesadv_ecb_256_encrypt"; syscfg=aesadv_ecb_256_encrypt.syscfg;; 32) ex="$EX/driverlib/empty"; syscfg=empty.syscfg;; 160) ex="$EX/driverlib/sysctl_mclk_syspll"; syscfg=sysctl_mclk_syspll.syscfg;; *) echo "clock must be 32, 160 or aes"; return 2;; esac
  rm -rf "$d"; mkdir -p "$d"
  "$SYSCFG" --compiler ticlang --product "$SDK/.metadata/product.json" --output "$d" "$ex/$syscfg" > "$d/syscfg.log" 2>&1 || { echo "SysConfig failed: $d/syscfg.log"; return 1; }
  sed "s/--stack_size=[0-9]*/--stack_size=${STACK:-8192}/" "$ex/ticlang/device_linker.cmd" > "$d/device_linker.cmd"
}
