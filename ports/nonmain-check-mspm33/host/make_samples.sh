#!/bin/bash
# Generate NONMAIN configurations from SDK example .syscfg files: SysConfig makes boot_config.c,
# TI Arm Clang compiles that one file to an object, and obj_to_hex.py keeps only its .BCRConfig and
# .BSLConfig bytes as <out dir>/<name>/<name>.hex (the files kept in samples/). The compiled object is
# not kept. Nothing is flashed.
# Usage: [SYSCFG=<path to sysconfig_cli.sh>] make_samples.sh <out dir>
set -e
HERE="$(cd "$(dirname "$0")/.." && pwd)"; REPO="$(cd "$HERE/../.." && pwd)"
TOOLPATHS_FAMILY=mspm33-cc; . "$REPO/tools/frl/toolpaths.sh"
SYSCFG="${SYSCFG:-/Applications/ti/sysconfig_1.28.0/sysconfig_cli.sh}"   # default: SysConfig 1.28.0 on the Mac
OUT="$1"; mkdir -p "$OUT"
EXD="$SDK/examples/nortos/LP_MSPM33C321A"
for rel in driverlib/flashctl_nonmain_memory_write/flashctl_nonmain_memory_write \
           driverlib/aesadv_gcm_128_enc_dec/aesadv_gcm_128_enc_dec \
           driverlib/aesadv_gcm_auto_128_enc_dec/aesadv_gcm_auto_128_enc_dec \
           security/debug_unlock_L2/debug_unlock_L2_secure/debug_unlock_L2_s \
           boot_manager/customer_secure_code/customer_secure_code; do
  n=$(basename "$rel"); d="$OUT/$n"; mkdir -p "$d"
  "$SYSCFG" --compiler ticlang --product "$SDK/.metadata/product.json" --output "$d" "$EXD/$rel.syscfg" > "$d/sysconfig.log" 2>&1 || { echo "$n: sysconfig failed"; continue; }
  if [ -f "$d/boot_config.c" ]; then
    "$CC/bin/tiarmclang" -c -mcpu=cortex-m33 -mthumb -D__MSPM33C321A__ -I"$SDK/source" -I"$SDK/source/third_party/CMSIS/Core/Include" -I"$d" "$d/boot_config.c" -o "$d/boot_config.o" > "$d/cc.log" 2>&1 \
      && python3 -I "$HERE/host/obj_to_hex.py" "$d/boot_config.o" "$d/$n.hex" && echo "$n: $n.hex" || echo "$n: compile failed"
  else echo "$n: no boot_config.c"; fi
done
