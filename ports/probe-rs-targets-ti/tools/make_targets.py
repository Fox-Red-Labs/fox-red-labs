#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-3-Clause
"""Build the two probe-rs target files from target-gen output.

Usage: make_targets.py <generated MSPM33 yaml> <generated AM13 yaml> <out dir>

What it changes in what target-gen wrote (and why):
  * keeps only the variants the lab has on the bench (MSPM33C321A, AM13E23019);
  * keeps only the MAIN flash algorithms; the NONMAIN / boot-configuration and
    data-flash algorithms are dropped, and no memory region that is programmable
    covers those areas, so probe-rs cannot write them;
  * drops pc_erase_all from every kept algorithm, so a chip erase is done as a
    sector-by-sector erase of MAIN only (the pack does not say what its erase-all
    entry point clears);
  * main-flash regions are Nvm without the access.write=false target-gen adds,
    and the secure alias of the MSPM33 main flash is Nvm too.
The algorithm blobs are TI's, from the CMSIS device family packs (BSD 3-clause,
notice carried in each file header).
"""
import re, sys, pathlib

def algos(text):
    body = text.split("\nflash_algorithms:\n", 1)[1]
    parts = re.split(r"(?m)^(?=- name: )", body)
    out = {}
    for p in parts:
        m = re.match(r"- name: (\S+)", p)
        if m:
            out[m.group(1)] = p
    return out

def strip_erase_all(block):
    return "".join(l for l in block.splitlines(True) if not l.startswith("  pc_erase_all:"))

M33NOTES = """# MSPM33 NONMAIN extent: the pack lists 2 kB at 0x80101800 (and 0x90101800 for the
# secure alias); the lab's own backups and board notes call NONMAIN 8 kB, read from
# 0x80100000 (0x80100000 to 0x80101FFF, the boot configuration sits at +0x1800). The
# TRM (SLAU962B, section 5.2.3) gives only the base 0x80101800 and no size. The
# non-writable NonMain_B0 and NonMain_B0_S regions below therefore span the larger
# 8 kB extent, so no later edit can map an algorithm onto either number. NONMAIN
# bank 1 (0x80113800, 2 kB, and its secure alias) is as the pack lists it.
# Not known: what the flash algorithm's erase entry does with an address outside its
# address_range (the blob was not disassembled); do not rely on the range check alone.
"""
AM13NOTES = """# AM13 FACTORY: the pack lists no factory or data-flash region, but the TRM (SPRUJF2B,
# section 13.2.3.1, Table 13-3) puts FACTORY at 0x60110000 and DATA at 0x60118000 (its
# Figure 13-2 shows FACTORY at 0x60118000). The non-writable Factory_Data region below
# covers 0x60110000 to 0x6011FFFF so no algorithm can be mapped onto it.
# AM13 RAM_C (0xC18000, 32 kB) is rwx RAM in the pack and is Ram here.
# Not known: what the flash algorithm's erase entry does with an address outside its
# address_range (the blob was not disassembled); do not rely on the range check alone.
"""

HDR = """# SPDX-License-Identifier: BSD-3-Clause
# Target description for probe-rs. Built and host-checked, not yet run on a board.
# The flash algorithm blobs (instructions: ...) are TI's, taken unchanged from the
# CMSIS device family pack named below, and stay under TI's licence:
#   Copyright (c) 2023, Texas Instruments Incorporated. All rights reserved.
#   BSD 3-clause: redistribution in binary form must reproduce this copyright
#   notice, the conditions and the disclaimer (full text: LICENSE-TI-PACK.txt in
#   this folder). Neither the name of Texas Instruments Incorporated nor of its
#   contributors may be used to endorse or promote products derived from this
#   software without specific prior written permission.
# {pack}
# Safety: no region below that is Nvm covers NONMAIN, the boot configuration or
# the factory area, and no algorithm for them is included. A bad write there can
# lock the part. Keep it that way. tools/check_targets.py and tools/negative_check.sh
# fail when one does.
{notes}"""

MSPM33 = HDR.format(pack="Pack: TexasInstruments.MSPM33C321A_DFP 1.0.0 (2026-05-04), MSPM33C_MAIN_1MB_{S,NS}.FLM", notes=M33NOTES) + """name: MSPM33C321A Series
manufacturer:
  id: 0x17
  cc: 0x0
generated_from_pack: true
pack_file_release: 1.0.0
variants:
- name: MSPM33C321A
  cores:
  - name: main
    type: armv8m
    core_access_options: !Arm
      ap: !v1 0
  memory_map:
  - !Nvm
    name: IROM1
    range:
      start: 0x0
      end: 0x100000
    cores:
    - main
    access:
      boot: true
  - !Nvm
    name: IROM1_S
    range:
      start: 0x10000000
      end: 0x10100000
    cores:
    - main
  - !Ram
    name: IRAM1
    range:
      start: 0x20000000
      end: 0x20040000
    cores:
    - main
  - !Ram
    name: IRAM1_S
    range:
      start: 0x30000000
      end: 0x30040000
    cores:
    - main
  - !Generic
    name: DataFlash
    range:
      start: 0x80000000
      end: 0x80008000
    cores:
    - main
    access:
      write: false
      execute: false
  - !Generic
    name: DataFlash_S
    range:
      start: 0x90000000
      end: 0x90008000
    cores:
    - main
    access:
      write: false
      execute: false
  - !Generic
    name: NonMain_B0
    range:
      start: 0x80100000
      end: 0x80102000
    cores:
    - main
    access:
      write: false
      execute: false
  - !Generic
    name: NonMain_B0_S
    range:
      start: 0x90100000
      end: 0x90102000
    cores:
    - main
    access:
      write: false
      execute: false
  - !Generic
    name: Factory_B0
    range:
      start: 0x80110000
      end: 0x80111000
    cores:
    - main
    access:
      write: false
      execute: false
  - !Generic
    name: Factory_B1
    range:
      start: 0x80111000
      end: 0x80112000
    cores:
    - main
    access:
      write: false
      execute: false
  - !Generic
    name: NonMain_B1
    range:
      start: 0x80113800
      end: 0x80114000
    cores:
    - main
    access:
      write: false
      execute: false
  - !Generic
    name: NonMain_B1_S
    range:
      start: 0x90113800
      end: 0x90114000
    cores:
    - main
    access:
      write: false
      execute: false
  flash_algorithms:
  - mspm33c_main_1mb_s
  - mspm33c_main_1mb_ns
flash_algorithms:
"""

AM13 = HDR.format(pack="Pack: TexasInstruments.AM13E230X_DFP 1.0.0 (2026-07-07), AM13E23019_Main_Bank{0,1}.FLM", notes=AM13NOTES) + """name: AM13E230X Series
manufacturer:
  id: 0x17
  cc: 0x0
generated_from_pack: true
pack_file_release: 1.0.0
variants:
- name: AM13E23019
  cores:
  - name: main
    type: armv8m
    core_access_options: !Arm
      ap: !v1 0
  memory_map:
  - !Nvm
    name: Flash_Bank0
    range:
      start: 0x0
      end: 0x40000
    cores:
    - main
    access:
      boot: true
  - !Nvm
    name: Flash_Bank1
    range:
      start: 0x40000
      end: 0x80000
    cores:
    - main
  - !Ram
    name: RAM_C
    range:
      start: 0xc18000
      end: 0xc20000
    cores:
    - main
  - !Ram
    name: RAM_S
    range:
      start: 0x20000000
      end: 0x20018000
    cores:
    - main
  - !Generic
    name: NonMain
    range:
      start: 0x60100000
      end: 0x60102000
    cores:
    - main
    access:
      write: false
      execute: false
  - !Generic
    name: Factory_Data
    range:
      start: 0x60110000
      end: 0x60120000
    cores:
    - main
    access:
      write: false
      execute: false
  flash_algorithms:
  - am13e23019_main_bank0
  - am13e23019_main_bank1
flash_algorithms:
"""

def build(hdr, src, keep, dst):
    a = algos(pathlib.Path(src).read_text())
    body = "".join(strip_erase_all(a[k]) for k in keep)
    pathlib.Path(dst).write_text(hdr + body)

if __name__ == "__main__":
    m, a, out = sys.argv[1:4]
    out = pathlib.Path(out); out.mkdir(parents=True, exist_ok=True)
    build(MSPM33, m, ["mspm33c_main_1mb_s", "mspm33c_main_1mb_ns"], out / "MSPM33C321A_Series.yaml")
    build(AM13, a, ["am13e23019_main_bank0", "am13e23019_main_bank1"], out / "AM13E230X_Series.yaml")
    print("wrote", sorted(p.name for p in out.iterdir()))
