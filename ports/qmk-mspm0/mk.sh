#!/bin/bash
# Fast rebuild after build.sh has generated the QMK intermediate files: copies the overlay and keyboard, then runs make directly (no qmk CLI start-up per file).
set -eu
HERE="$(cd "$(dirname "$0")" && pwd)"; Q="${QMK_DIR:?set QMK_DIR}"
export PATH="${QMK_VENV:?}/bin:${GCC_BIN:?}:${MAKE_BIN:?}:$PATH" QMK_HOME="$Q" MSPM0_SDK="${MSPM0_SDK:?}"
cd "$Q"; cp -R "$HERE/overlay/." lib/chibios-contrib/; rsync -a --delete "$HERE/keyboard/" keyboards/frl/lp_mspm0g5187/
make -r -R -f builddefs/build_keyboard.mk FRL_EEPROM="${FRL_EEPROM:-}" KEYBOARD=frl/lp_mspm0g5187 KEYMAP=default KEYBOARD_FILESAFE=frl_lp_mspm0g5187 TARGET=frl_lp_mspm0g5187_default VERBOSE=false COLOR=false SILENT=false QMK_BIN=qmk "$@"
