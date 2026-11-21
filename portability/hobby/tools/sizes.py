#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-3-Clause
"""Flash and RAM used, from a TI Arm Clang linker map: the 'used' column of the memory configuration table
(FLASH, and SRAM or its banks). RAM includes the stack the linker file reserves.

  python3 sizes.py maps/<build>-<board>.map        prints "flash=<n> ram=<n>"
  python3 sizes.py --table                         prints a Markdown table of every map in maps/
"""
import re
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent.parent


def used(map_path):
    flash = ram = 0
    inside = False
    for line in Path(map_path).read_text().splitlines():
        if "MEMORY CONFIGURATION" in line:
            inside = True
            continue
        if inside and "SEGMENT ALLOCATION MAP" in line:
            break
        m = re.match(r"\s*(\w+)\s+([0-9a-f]{8})\s+([0-9a-f]{8})\s+([0-9a-f]{8})\s+([0-9a-f]{8})", line)
        if inside and m:
            name, used_b = m.group(1), int(m.group(4), 16)
            if name == "FLASH":
                flash += used_b
            elif name.startswith("SRAM"):
                ram += used_b
    return flash, ram


def main():
    if sys.argv[1:] == ["--table"]:
        rows = {}
        for p in sorted((HERE / "maps").glob("*.map")):
            build, board = p.stem.rsplit("-", 1) if p.stem.count("-") and p.stem.split("-")[-1].startswith("mspm0") else (p.stem, "")
            build = p.stem[: p.stem.rindex("-mspm0")]
            board = p.stem[p.stem.rindex("-mspm0") + 1:]
            rows.setdefault(build, {})[board] = used(p)
        boards = ["mspm0g3519", "mspm0g3507", "mspm0l1306"]
        print("| Build | " + " | ".join(f"{b} flash | {b} RAM" for b in boards) + " |")
        print("|---|" + "--:|" * (2 * len(boards)))
        for build, r in rows.items():
            print(f"| {build} | " + " | ".join(f"{r[b][0]:,} | {r[b][1]:,}" if b in r else "- | -" for b in boards) + " |")
        return
    f, r = used(sys.argv[1])
    print(f"flash={f} ram={r}")


if __name__ == "__main__":
    main()
