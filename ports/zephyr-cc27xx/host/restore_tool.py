#!/usr/bin/env python3
"""Helper for restore.sh.

  python3 restore_tool.py hex <backup folder> <out.hex>    .hex of main flash, CCFG and SCFG from flash.bin, CCFG.bin, SCFG.bin
  python3 restore_tool.py compare <backup folder>          compare after-flash.bin, after-CCFG.bin and after-SCFG.bin with the backup

compare prints the number of differing main-flash bytes and the sectors they lie in, and whether CCFG and SCFG read back equal.
Exit 0 when CCFG and SCFG are equal and main flash differs in no more than one 4 kB sector, 1 otherwise.
"""
import sys
from pathlib import Path


def ihex(chunks):
    def rec(a16, typ, data):
        b = bytes([len(data), a16 >> 8, a16 & 0xFF, typ]) + data
        return ":" + (b + bytes([(-sum(b)) & 0xFF])).hex().upper()
    lines, upper = [], None
    for base, data in chunks:
        for o in range(0, len(data), 16):
            a = base + o
            if a >> 16 != upper:
                upper = a >> 16; lines.append(rec(0, 4, upper.to_bytes(2, "big")))
            lines.append(rec(a & 0xFFFF, 0, data[o:o + 16]))
    return "\n".join(lines + [":00000001FF"]) + "\n"


def main():
    cmd, b = sys.argv[1], Path(sys.argv[2])
    if cmd == "hex":
        fl, cc, sc = (b / "flash.bin").read_bytes().rstrip(b"\xff"), (b / "CCFG.bin").read_bytes(), (b / "SCFG.bin").read_bytes()
        assert len(cc) == 2048 and len(sc) == 1024, "CCFG must be 2,048 bytes and SCFG 1,024"
        Path(sys.argv[3]).write_text(ihex([(0, fl), (0x4E020000, cc), (0x4E040000, sc)]))
        print(f"wrote {sys.argv[3]}: main flash {len(fl)} bytes (trailing 0xFF dropped), CCFG {len(cc)}, SCFG {len(sc)}")
        return 0
    a, r = (b / "flash.bin").read_bytes(), (b / "after-flash.bin").read_bytes()
    diffs = [i for i in range(min(len(a), len(r))) if a[i] != r[i]]
    sectors = sorted({i // 4096 for i in diffs})
    print(f"main flash: backup {len(a)} bytes, read back {len(r)} bytes, differing bytes {len(diffs)}"
          + (f", in sectors {', '.join(f'0x{s * 4096:X}' for s in sectors)}" if diffs else ""))
    ok = len(a) == len(r) and len(sectors) <= 1
    for n in ("CCFG", "SCFG"):
        x, y = (b / f"{n}.bin").read_bytes(), (b / f"after-{n}.bin").read_bytes()
        same = x == y
        ok = ok and same
        print(f"{n}: read back {'equal to the backup' if same else 'DIFFERS from the backup'} ({len(y)} of {len(x)} bytes read)")
    print("RESTORE OK" if ok else "RESTORE NOT CLEAN: check the lines above")
    return 0 if ok else 1


sys.exit(main())
