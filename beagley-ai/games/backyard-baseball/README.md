# Backyard Baseball '97 in ScummVM on the BeagleY-AI

Status 2026-11-16: **plays on the board past Play Ball.** Driven with a virtual mouse: clubhouse, Pick-Up Window, Play Ball, announcers, a live at-bat with a strikeout. The Steam scripts underflowed the stack 5 times at Play Ball and the patch tolerated each one (`../../bench/games/bb-playball-2026-11-16.log`). It starts from the TV menu's Baseball tile.

The Steam re-release (appid 3170540) is a bought copy; you need your own. Steam lists it for Windows only. It is a SCUMM HE game, so ScummVM can run it without Windows. Two things stopped it on the AM62L (`docs/experiments/2026-10-25-am62l-steam-box64.md`, ScummVM section):

| Stop | Cause | Change in `scummvm-baseball.patch` |
|---|---|---|
| Copy not recognised | The Steam files' `BASEBALL.HE0` MD5 `b855daca2b7c40fc45592cdf5ce54f86` is not in ScummVM v2026.4.0's table, which knows only `ff90541c...` | Add the MD5 as the same Steam Windows variant (`engines/scumm/scumm-md5.h`), in sorted order: detection uses `bsearch`, so an entry out of order is never found |
| Assertion on `_scummStackPos` at Play Ball | The re-release's changed scripts pop below the bottom of the VM stack; the original program has no bounds check, ScummVM asserts (ScummVM ticket #15412, still open on v2026.4.0) | `push` and `pop` use a 256-slot shadow area below zero instead of asserting, and log the first five underflows (`engines/scumm/script.cpp`) |

The patch also skips ScummVM's startup warning about the re-release's patched scripts, which otherwise needs a click before the title.

## Build (on the board, 1,550 s)

In a Debian trixie arm64 container (`moonlight` on the board, `/root/gamestream` mounted at `/w`):

    git clone --depth 1 --branch v2026.4.0 https://github.com/scummvm/scummvm.git && cd scummvm
    git apply scummvm-baseball.patch
    ./configure --disable-all-engines --enable-engine=scumm,he --disable-debug --enable-release
    make -j4          # 28,014,144-byte scummvm binary

Packages: `build-essential pkg-config libsdl2-dev libsdl2-net-dev libfreetype-dev libpng-dev zlib1g-dev libjpeg-dev`.

## Next

1. Plug a USB mouse (or a USB gamepad: left stick moves the pointer, A clicks) into the board and play to Play Ball; read the underflow warnings in the log.
2. If the shadow stack is wrong for this game, the warning count and positions say where; compare against the original program's behaviour.
3. Wireless play needs a USB receiver: the kernel has no Bluetooth adapter in use and no PlayStation, Nintendo or xpad drivers, only generic USB HID.
