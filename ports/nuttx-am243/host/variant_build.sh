#!/bin/bash
# Build the lp-am243:nsh configuration with some options changed, in a tree that build.sh has already prepared.
#   variant_build.sh <name> [CONFIG_X=y | CONFIG_X=value | CONFIG_X=n ...]
# Needs NUTTX_WORK (the folder build.sh used) and GNU_ARM_BIN. Output: $OUT/<name>.elf and $OUT/<name>.config.diff (the options
# that differ from the stock .config after `make olddefconfig`, so an option that a dependency switched off shows up).
set -eu
HERE="$(cd "$(dirname "$0")" && pwd)"; NAME="${1:?name}"; shift
WORK="${NUTTX_WORK:?}"; OUT="${OUT:?}"; mkdir -p "$OUT"
export PATH="$GNU_ARM_BIN:$HERE:$WORK/venv/bin:$PATH"
cd "$WORK/nuttx"
[ -f "$OUT/config.base" ] || cp .config "$OUT/config.base"
cp "$OUT/config.base" .config
for o in "$@"; do
  k="${o%%=*}"; v="${o#*=}"
  case "$v" in y) kconfig-tweak --file .config --enable "$k";; n) kconfig-tweak --file .config --disable "$k";; *) kconfig-tweak --file .config --set-val "$k" "$v";; esac
done
make olddefconfig > "$OUT/$NAME.olddefconfig.log" 2>&1 || true
diff "$OUT/config.base" .config > "$OUT/$NAME.config.diff" || true
make -j"${JOBS:-4}" > "$OUT/$NAME.build.log" 2>&1 && { cp nuttx "$OUT/$NAME.elf"; arm-none-eabi-size nuttx | tail -1 > "$OUT/$NAME.size"; echo "BUILT $NAME"; } || { echo "BUILD FAILED $NAME"; tr '\033\r' '\n\n' < "$OUT/$NAME.build.log" | grep -i "error" | head -5; exit 1; }
