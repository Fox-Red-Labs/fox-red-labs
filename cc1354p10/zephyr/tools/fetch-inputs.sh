#!/bin/bash
# SPDX-License-Identifier: Apache-2.0
# Copyright (c) 2026, rupolom
# Fetch the inputs build.sh needs into one new folder, the way the author's workspace was
# put together: release archives from GitHub, no west, no root. See README.md, "What it needs".
#
#   SUBG_ZEPHYR_TI=<new folder> tools/fetch-inputs.sh
#
# The folder (default ~/zephyr-ti) must not exist yet; the script refuses if it does and
# deletes nothing outside the new folder. It downloads about 450 MB and the folder ends near 3.3 GB. Linux on
# x86-64 only (the Zephyr SDK archives named below are for that host).
#
# Needs on the PATH: curl, git (2.25 or later), tar with xz, sha256sum, and a python3 that
# can make a virtual environment (SUBG_HOST_PYTHON names another one). cmake, ninja and
# patch are needed by build.sh later and are not fetched. If the script stops part-way it
# says so and leaves the folder; remove the folder before running it again.
#
# What it fetches, each at the revision the README's table names:
#   zephyr/              Zephyr v4.5.0, the tag's archive checked against a sha256 written in this script
#   zephyr-sdk-1.0.1/    Zephyr SDK 1.0.1: minimal bundle, arm-zephyr-eabi toolchain, host
#                        tools (for dtc). Checked against the release's sha256.sum. The
#                        SDK's setup.sh is not run, so nothing is registered outside the folder.
#   py/                  a Python virtual environment with the packages the build uses, at the
#                        versions this script lists (dl/requirements.txt)
#   modules/...          the seven Zephyr modules of the `want =` line, at the revisions
#                        zephyr/west.yml pins: cmsis, cmsis_6 and picolibc (hello uses these),
#                        hal_ti (only an in-tree board uses it) and openthread, mbedtls and
#                        tf-psa-crypto (for the later pieces)
#   hal_ti/              zephyrproject-rtos/hal_ti at commit 5e2cb42ecb5c
#   hal-cc13x4/          device files from TI's SimpleLink CC13xx/CC26xx SDK 8.30.01.01 (tag
#                        lpf2-8.30.01.01 of TexasInstruments/cc13xx_cc26xx_sdk), copied by
#                        make-hal-overlay.sh from a partial checkout under dl/
# Downloaded archives stay in dl/.
# Not fetched: the files of Zephyr pull request #116784. They are kept in the repository,
# under third-party/zephyr-pr-116784 (README.md says where), and build.sh takes them from there.
#
# build.sh looks for hal_ti under $HOME by default; after this script, set
#   export HAL_TI_LPF2=<folder>/hal_ti/simplelink_lpf2
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
ZT=${SUBG_ZEPHYR_TI:-$HOME/zephyr-ti}
HOSTPY=${SUBG_HOST_PYTHON:-python3}
GH=https://github.com
ZR=$GH/zephyrproject-rtos
HAL_TI_COMMIT=5e2cb42ecb5c
TI_SDK_TAG=lpf2-8.30.01.01
TI_SDK_COMMIT=5b31d0a49033

[ -e "$ZT" ] && { echo "$ZT exists already; name a new folder with SUBG_ZEPHYR_TI" >&2; exit 1; }
[ "$(uname -s)-$(uname -m)" = Linux-x86_64 ] || { echo "Linux on x86-64 only" >&2; exit 1; }
for t in curl git tar xz sha256sum; do
  command -v "$t" > /dev/null || { echo "missing tool: $t" >&2; exit 1; }
done
"$HOSTPY" -c 'import venv, ensurepip' 2> /dev/null ||
  { echo "$HOSTPY cannot make a virtual environment; name another with SUBG_HOST_PYTHON" >&2; exit 1; }

mkdir -p "$ZT/dl"
cd "$ZT"
ZT=$(pwd)
trap 'rc=$?; [ $rc = 0 ] || echo "stopped (exit $rc); $ZT is incomplete: remove it before running again" >&2' EXIT
get() { echo "fetching $2"; curl -fsSL --retry 3 -o "dl/$2" "$1"; }
# unpack <archive in dl/> <folder>: the archive's one top folder becomes <folder>
unpack() { mkdir -p "$2"; tar xf "dl/$1" -C "$2" --strip-components=1; }

# Zephyr
get $ZR/zephyr/archive/refs/tags/v4.5.0.tar.gz zephyr-v4.5.0.tar.gz
# sha256 of the archive as downloaded on 2026-12-05 (the one the results were built from)
(cd dl && echo "326614eef9f65c8c37e83e47870cb93d0f570a1c495f5d89da6b4d85ea6b9cb6  zephyr-v4.5.0.tar.gz" | sha256sum -c -)
unpack zephyr-v4.5.0.tar.gz zephyr

# Zephyr SDK
REL=$ZR/sdk-ng/releases/download/v1.0.1
SDKFILES="zephyr-sdk-1.0.1_linux-x86_64_minimal.tar.xz toolchain_gnu_linux-x86_64_arm-zephyr-eabi.tar.xz hosttools_linux-x86_64.tar.xz"
get $REL/sha256.sum sdk_sha256.sum
for f in $SDKFILES; do
  get $REL/$f $f
  (cd dl && grep "  $f\$" sdk_sha256.sum | sha256sum -c -)
done
tar xf dl/zephyr-sdk-1.0.1_linux-x86_64_minimal.tar.xz
mkdir -p zephyr-sdk-1.0.1/gnu zephyr-sdk-1.0.1/hosttools
tar xf dl/toolchain_gnu_linux-x86_64_arm-zephyr-eabi.tar.xz -C zephyr-sdk-1.0.1/gnu
tar xf dl/hosttools_linux-x86_64.tar.xz -C zephyr-sdk-1.0.1/hosttools
(cd zephyr-sdk-1.0.1/hosttools && ./zephyr-sdk-x86_64-hosttools-standalone-0.10.sh -y -d . > "$ZT/dl/hosttools-install.log" 2>&1) ||
  { echo "host-tools installer failed, see $ZT/dl/hosttools-install.log" >&2; exit 1; }

# Python
"$HOSTPY" -m venv py
# The versions the results were built with: the build's eight packages and what pip pulls in with them.
cat > dl/requirements.txt <<'EOT'
anytree==2.13.0
attrs==26.1.0
colorama==0.4.6
docopt==0.6.2
intelhex==2.3.0
jsonschema==4.26.0
jsonschema-specifications==2025.9.1
packaging==26.4
pyelftools==0.33
pykwalify==1.8.0
python-dateutil==4.0.0
PyYAML==6.0.4
referencing==0.37.0
rpds-py==2026.9.1
ruamel.yaml==0.19.1
typing_extensions==4.16.0
tzdata==2026.6
west==1.5.0
EOT
py/bin/pip install -q --no-cache-dir -r dl/requirements.txt

# Zephyr modules, at the revisions zephyr/west.yml pins
py/bin/python3 - > dl/modules.txt <<'EOT'
import yaml
want = {"cmsis", "cmsis_6", "picolibc", "hal_ti", "openthread", "mbedtls", "tf-psa-crypto"}
for p in yaml.safe_load(open("zephyr/west.yml"))["manifest"]["projects"]:
    if p["name"] in want:
        print(p.get("repo-path", p["name"]), p["revision"], p.get("path", p["name"]))
EOT
[ "$(grep -c "" dl/modules.txt)" = 7 ] || { echo "west.yml did not name all seven modules" >&2; exit 1; }
while read -r repo rev path; do
  get $ZR/$repo/archive/$rev.tar.gz "$repo-$rev.tar.gz"
  unpack "$repo-$rev.tar.gz" "$path"
done < dl/modules.txt

# hal_ti (not the revision west.yml pins; that one is under modules/hal/ti)
get $ZR/hal_ti/archive/$HAL_TI_COMMIT.tar.gz hal_ti-$HAL_TI_COMMIT.tar.gz
top=$({ tar tzf dl/hal_ti-$HAL_TI_COMMIT.tar.gz || true; } | head -1)   # head ends the pipe early
case $top in hal_ti-$HAL_TI_COMMIT*) ;; *) echo "hal_ti archive is not commit $HAL_TI_COMMIT" >&2; exit 1 ;; esac
unpack hal_ti-$HAL_TI_COMMIT.tar.gz hal_ti

# TI device files: a partial checkout of the SDK, then make-hal-overlay.sh copies from it
git clone -q --filter=blob:none --no-checkout --depth 1 --branch $TI_SDK_TAG \
  $GH/TexasInstruments/cc13xx_cc26xx_sdk dl/ti-sdk
# The pattern file is written directly: "git sparse-checkout set" picks cone mode on newer
# git (seen with 2.54) and then checks out the repository's root files as well.
git -C dl/ti-sdk config core.sparseCheckout true
git -C dl/ti-sdk config core.sparseCheckoutCone false
mkdir -p dl/ti-sdk/.git/info
printf '%s\n' '/source/ti/devices/cc13x4_cc26x4/' > dl/ti-sdk/.git/info/sparse-checkout
git -C dl/ti-sdk checkout -q
got=$(git -C dl/ti-sdk rev-parse HEAD)
[ "${got:0:12}" = "$TI_SDK_COMMIT" ] || { echo "TI SDK tag is not commit $TI_SDK_COMMIT" >&2; exit 1; }
SUBG_SIMPLELINK_SDK=$ZT/dl/ti-sdk CC13X4_HAL=$ZT/hal-cc13x4 bash "$HERE/make-hal-overlay.sh" > dl/make-hal-overlay.log
echo "hal-cc13x4: $(find hal-cc13x4 -type f | wc -l) files"

echo "done: $ZT"
echo "before build.sh, set:"
echo "  export SUBG_ZEPHYR_TI=$ZT"
echo "  export HAL_TI_LPF2=$ZT/hal_ti/simplelink_lpf2"
