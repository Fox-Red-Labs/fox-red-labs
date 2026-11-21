#!/bin/bash
# Make the Zephyr tree the MSPM33 and AM13 runs used: Zephyr main at 1405adc9a (2026-10-20), open TI pull requests
# 110526 (UNICOMM UART and I2C, also the AM13 console) and 118511 (GPIO), then this folder's I2C NACK fix.
#   zephyr-tree-m33.sh <folder>      needs git and about 1.5 GB (a blobless clone: the first checkout downloads for ~10 minutes)
set -euo pipefail
DEST="${1:?folder}"; HERE="$(cd "$(dirname "$0")" && pwd)"
BASE=1405adc9a6042353ff791573d913fa6b202580a6
I2C_SHA=3868a23ad47a797f80d7f25f67e238187be9155a     # pull request 110526
GPIO_SHA=947aac340145f993845daf216c193f93c3b4a9a4    # pull request 118511
mkdir -p "$DEST"; cd "$DEST"
git clone --filter=blob:none https://github.com/zephyrproject-rtos/zephyr.git zephyr
cd zephyr
git config user.email you@example.com; git config user.name you
git checkout -q -b m33 "$BASE"
git fetch -q origin pull/110526/head pull/118511/head
git merge -q --no-edit "$I2C_SHA"
if ! git merge -q --no-edit "$GPIO_SHA"; then
  # The two pull requests edit the same lines of the board file and the SoC dtsi; keep both sides.
  python3 - <<'PY'
import re
p='dts/arm/ti/mspm33c/mspm33c.dtsi'; s=open(p).read()
s=re.sub(r"<<<<<<< HEAD\n(.*?)=======\n.*?>>>>>>> [^\n]*\n", r"\1", s, flags=re.S); open(p,'w').write(s)
p='boards/ti/lp_mspm33c321a/lp_mspm33c321a.dts'; s=open(p).read()
s=re.sub(r"<<<<<<< HEAD\n(#include <zephyr/dt-bindings/pinctrl/mspm0-pinctrl.h>\n)=======\n(.*?)>>>>>>> [^\n]*\n", r"\1\2", s, flags=re.S)
s=re.sub(r"<<<<<<< HEAD\n(.*?)=======\n(.*?)>>>>>>> [^\n]*\n", lambda m: m.group(1)+"\n"+m.group(2), s, flags=re.S)
open(p,'w').write(s)
PY
  ! grep -rq '^<<<<<<<' dts boards/ti || { echo "error: unresolved conflict" >&2; exit 1; }
  git add -A; git commit -q -m "merge gpio"
fi
git apply "$HERE/i2c-nack-timeout.diff"
# twister only: let the cross-compile toolchain variant pass the board filter
sed -i.bak 's/^  - zephyr$/  - zephyr\n  - cross-compile/' boards/ti/lp_mspm33c321a/lp_mspm33c321a.yaml boards/ti/lp_am13e230/lp_am13e230.yaml
cp "$HERE/gpio_basic_api-lp_mspm33c321a.overlay" tests/drivers/gpio/gpio_basic_api/boards/lp_mspm33c321a.overlay
echo "done: $PWD  (then west init -l zephyr; west update hal_ti cmsis_6 picolibc; build with build-m33.sh)"
