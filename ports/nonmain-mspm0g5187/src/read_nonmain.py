#!/usr/bin/env python3 -I
"""read_nonmain.py <probe serial> <out.bin> [bytes]: read-only dump of NONMAIN (0x41C00000) and FLASHCTL GBLINFO0 (sector size) and the bank info words through the repo's OpenOCD route. Writes nothing to the chip."""
import sys
sys.path.insert(0, 'tools/frl')
import target, core

serial, out = sys.argv[1], sys.argv[2]
n = int(sys.argv[3]) if len(sys.argv) > 3 else 1024
cmds = [f"dump_image {out} 0x41C00000 {n}", "mdw 0x400CE3F0 8"]
code, o = target.run(core.board_route('mspm0g5187'), serial, cmds, timeout=90)
print("exit", code)
print((o or '')[-900:].replace(serial, '<probe serial>'))
