#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright (c) 2026, rupolom
"""Make the files to flash from the two hex files TI's Matter build leaves for a cc13x4 app.

TI's recipe converts the signed image with `--change-addresses=0x6080`
(ti_simplelink_executable.gni), so its MCUboot header lands at 0x6080. MCUboot reads the
header at 0x6000, the start of its primary slot (0x6000 to 0xF8000), and the app is linked
with its vectors at 0x6080, so the combined hex from TI's build does not start. This moves
the signed image down by 0x80 and joins it to the bootloader.

Both files hold main flash only. The chip's customer configuration (CCFG, at 0x50000000),
which TI's bootloader hex carries, is left out, so writing them leaves the chip's own.

  <out>.hex                  bootloader and app; stored settings are kept
  <out>-blank-settings.hex   the same plus 0xFF over the settings area (0xF8800, 24 kB),
                             so the light starts with no network and no fabric

Usage: python3 -I make-flash-hex.py <...mcubootloader.hex> <..._header.hex> <out>
"""
import sys

SHIFT = 0x80
SLOT = (0x6000, 0xF8000)
SETTINGS = (0xF8800, 0xFE800)  # CONFIG_NVSINTERNAL in TI's chip_cc1354p10_*.syscfg
CCFG = 0x50000000


def load(path):
    base, mem = 0, {}
    for line in open(path):
        line = line.strip()
        if not line.startswith(':'):
            continue
        n, addr, typ = int(line[1:3], 16), int(line[3:7], 16), int(line[7:9], 16)
        if typ == 4:
            base = int(line[9:13], 16) << 16
        elif typ == 2:
            base = int(line[9:13], 16) << 4
        elif typ == 0:
            for i, b in enumerate(bytes.fromhex(line[9:9 + 2 * n])):
                mem[base + addr + i] = b
    return mem


def rec(typ, addr, data):
    body = bytes([len(data), (addr >> 8) & 0xFF, addr & 0xFF, typ]) + data
    return ':' + body.hex().upper() + f'{(-sum(body)) & 0xFF:02X}'


def dump(mem, path):
    out, upper = [], None
    addrs = sorted(mem)
    i = 0
    while i < len(addrs):
        a = addrs[i]
        chunk = bytearray([mem[a]])
        while i + 1 < len(addrs) and addrs[i + 1] == a + len(chunk) and len(chunk) < 16 and ((a + len(chunk)) & 0xFFFF):
            i += 1
            chunk.append(mem[addrs[i]])
        if a >> 16 != upper:
            upper = a >> 16
            out.append(rec(4, 0, bytes([upper >> 8, upper & 0xFF])))
        out.append(rec(0, a & 0xFFFF, bytes(chunk)))
        i += 1
    out.append(':00000001FF')
    open(path, 'w', newline='\n').write('\n'.join(out) + '\n')


boot, signed, out = load(sys.argv[1]), load(sys.argv[2]), sys.argv[3]
image = {a: b for a, b in boot.items() if a < CCFG}
image.update({a - SHIFT: b for a, b in signed.items()})
if bytes(image.get(SLOT[0] + k, 0xFF) for k in range(4)) != bytes.fromhex("3db8f396"):
    sys.exit("no MCUboot header at 0x6000: the input files are not what this script expects")
if max(image) >= SLOT[1]:
    sys.exit(f"image runs past the end of the slot: 0x{max(image):X}")
dump(image, f"{out}.hex")
image.update({a: 0xFF for a in range(*SETTINGS)})
dump(image, f"{out}-blank-settings.hex")
