#!/bin/bash
# Fetch Apache NuttX 13.1.1 (nuttx and nuttx-apps, pinned tags), copy in this port's overlay, configure lp-am243:nsh and build.
# BUILD ONLY: never touches a probe or a board.
#   NUTTX_WORK   working folder for the two clones and the venv (default $TMPDIR/nuttx-work; needs about 1 GB)
#   GNU_ARM_BIN  folder holding arm-none-eabi-gcc (default: whatever is on PATH); GNU Arm Embedded 14.3.rel1 was used
#   MAKE         GNU make 4 or newer (default make)
#   BUILD_SYSTEM make (default) or cmake: cmake configures out of tree with Ninja (needs cmake and ninja) and builds there
# Output: $OUT/nuttx (ELF), nuttx.map, size.txt        (OUT default ./out-nuttx)
set -eu
HERE="$(cd "$(dirname "$0")" && pwd)"
WORK="${NUTTX_WORK:-${TMPDIR:-/tmp}/nuttx-work}"; OUT="${OUT:-$PWD/out-nuttx}"; MAKE="${MAKE:-make}"
TAG=nuttx-13.1.1
NX_COMMIT=4268617f28ad0ed7e900a081ea1b33c9347458b3; APPS_COMMIT=3c772ea35b9245972e18999828f7b533e6fc57cc
mkdir -p "$WORK" "$OUT"
[ -n "${GNU_ARM_BIN:-}" ] && export PATH="$GNU_ARM_BIN:$PATH"
command -v arm-none-eabi-gcc >/dev/null || { echo "no arm-none-eabi-gcc on PATH (set GNU_ARM_BIN)"; exit 1; }
if [ ! -d "$WORK/venv" ]; then python3 -m venv "$WORK/venv"; "$WORK/venv/bin/pip" -q install kconfiglib; fi
export PATH="$HERE/host:$WORK/venv/bin:$PATH"          # host/ has stand-ins for kconfig-tweak and flock (neither is on macOS)
for r in nuttx nuttx-apps; do
  d=$WORK/${r/nuttx-apps/apps}
  [ -d "$d" ] || git clone -q --depth 1 --branch "$TAG" "https://github.com/apache/$r.git" "$d"
done
[ "$(git -C "$WORK/nuttx" rev-parse HEAD)" = "$NX_COMMIT" ] && [ "$(git -C "$WORK/apps" rev-parse HEAD)" = "$APPS_COMMIT" ] || { echo "pinned commits differ"; exit 1; }
cd "$WORK/nuttx"
if [ ! -f arch/arm/src/am243x/Make.defs ]; then            # overlay not applied yet
  git apply "$HERE/overlay/kconfig.patch" "$HERE/overlay/armv7r-cmake.patch"
  cp -R "$HERE/overlay/arch" "$HERE/overlay/boards" "$HERE/overlay/Documentation" .
  cp -R "$HERE/overlay/apps/examples/frlswitch" "$WORK/apps/examples/"
fi
if [ "${BUILD_SYSTEM:-make}" = cmake ]; then
  cmake -B "$WORK/cbuild" -DBOARD_CONFIG=lp-am243:nsh -GNinja > "$OUT/configure.log" 2>&1 || { echo "CMAKE CONFIGURE FAILED"; tail "$OUT/configure.log"; exit 1; }
  cmake --build "$WORK/cbuild" -j"${JOBS:-8}" > "$OUT/build.log" 2>&1 || { echo "BUILD FAILED"; grep -i "error" "$OUT/build.log" | head; exit 1; }
  cd "$WORK/cbuild"
else
[ -f .config ] || ./tools/configure.sh -m lp-am243:nsh > "$OUT/configure.log" 2>&1
"$MAKE" -j"${JOBS:-8}" > "$OUT/build.log" 2>&1 || { echo "BUILD FAILED"; tr '\033\r' '\n\n' < "$OUT/build.log" | grep -i "error" | head; exit 1; }
fi
cp nuttx "$OUT/nuttx"; cp System.map "$OUT/System.map" 2>/dev/null || true
echo "nuttx $TAG lp-am243:nsh (ostest, procfs, frlswitch), arm-none-eabi-gcc $(arm-none-eabi-gcc -dumpversion), -Os" > "$OUT/size.txt"
arm-none-eabi-size -A nuttx | grep -E "^\.(vectors|text|rodata|ARM.exidx|data|bss|init_section|noinit) " >> "$OUT/size.txt"
arm-none-eabi-size nuttx >> "$OUT/size.txt"
grep -E " (_etext|_edata|_ebss|g_idle_topstack)$" System.map >> "$OUT/size.txt"
cat "$OUT/size.txt"; echo "built $OUT/nuttx"
