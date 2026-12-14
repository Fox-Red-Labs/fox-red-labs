#!/bin/bash
# setup.sh: prepare the work folder that build.sh needs. Run once, then use build.sh.
#   WORK=<new work folder>  ZW=<modules folder>  ZEPHYR_CLONE=<an existing Zephyr git clone>  TC=<SDK arm-zephyr-eabi folder>
# Makes two git worktrees under $WORK (z450 at tag v4.5.0, zmain at commit 2187a85b3e7), writes $WORK/.west/config,
# and checks that the tools and module folders build.sh expects are present. Nothing is written outside $WORK,
# except that git records each worktree in the clone's own .git folder (undo with: git -C "$ZEPHYR_CLONE" worktree remove <folder>).
# It does not install anything: $ZW (venv with west, and the modules) and the Zephyr SDK 0.17.4 are yours to provide.
set -u
WORK="${WORK:?set WORK to the new work folder}"
ZW="${ZW:?set ZW to the modules folder}"
ZEPHYR_CLONE="${ZEPHYR_CLONE:?set ZEPHYR_CLONE to an existing Zephyr git clone}"
TC="${TC:-}"
TAG=v4.5.0
MAIN_COMMIT=2187a85b3e7

git -C "$ZEPHYR_CLONE" rev-parse --git-dir >/dev/null 2>&1 || { echo "STOP: ZEPHYR_CLONE is not a git clone"; exit 1; }
git -C "$ZEPHYR_CLONE" rev-parse -q --verify "$TAG^{commit}" >/dev/null || { echo "STOP: tag $TAG not in the clone (git fetch --tags)"; exit 1; }
git -C "$ZEPHYR_CLONE" rev-parse -q --verify "$MAIN_COMMIT^{commit}" >/dev/null || { echo "STOP: commit $MAIN_COMMIT not in the clone (git fetch origin)"; exit 1; }
for t in z450 zmain; do [ -e "$WORK/$t" ] && { echo "STOP: $WORK/$t already exists; use a new WORK folder"; exit 1; }; done

mkdir -p "$WORK/.west" "$WORK/out" || exit 1
git -C "$ZEPHYR_CLONE" worktree add --detach "$WORK/z450" "$TAG" >/dev/null 2>&1 || { echo "STOP: worktree z450 failed"; exit 1; }
git -C "$ZEPHYR_CLONE" worktree add --detach "$WORK/zmain" "$MAIN_COMMIT" >/dev/null 2>&1 || { echo "STOP: worktree zmain failed"; exit 1; }
cat > "$WORK/.west/config" <<'CFG'
[manifest]
path = zmain
file = west.yml

[zephyr]
base = zmain
CFG
echo "OK   $WORK/z450 at $(git -C "$WORK/z450" rev-parse --short=11 HEAD) ($TAG)"
echo "OK   $WORK/zmain at $(git -C "$WORK/zmain" rev-parse --short=11 HEAD)"
echo "OK   $WORK/.west/config"

missing=0
chk() { if [ -e "$2" ]; then echo "OK   $1"; else echo "MISSING $1: $2"; missing=1; fi; }
chk "west venv (activate script)" "$ZW/.venv/bin/activate"
chk "west in the venv" "$ZW/.venv/bin/west"
chk "module picolibc" "$ZW/modules/lib/picolibc"
chk "module cmsis_6" "$ZW/modules/hal/cmsis_6"
chk "module hal_ti" "$ZW/modules/hal/ti"
chk "west.yml in zmain" "$WORK/zmain/west.yml"
if [ -z "$TC" ]; then echo "MISSING TC: set TC to the SDK's arm-zephyr-eabi folder"; missing=1
else chk "SDK compiler" "$TC/bin/arm-zephyr-eabi-gcc"; fi
for c in cmake ninja; do
  if command -v $c >/dev/null 2>&1 || [ -x "/opt/ST/STM32CubeCLT_1.22.0/Ninja/bin/$c" ]; then echo "OK   $c"; else echo "MISSING tool: $c (put it on PATH)"; missing=1; fi
done
if [ "$missing" = 1 ]; then echo "SETUP INCOMPLETE: install what is marked MISSING, then run build.sh"; exit 2; fi
echo "SETUP OK: export WORK ZW TC, then ./build.sh zmain samples/hello_world hello-main"
