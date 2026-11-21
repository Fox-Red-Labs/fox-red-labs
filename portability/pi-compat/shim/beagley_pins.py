"""BCM number -> (gpiochip number, line offset) from the kernel's own line names.

The BeagleY-AI device tree names its 40-pin header lines GPIO2 to GPIO27 after the
Raspberry Pi BCM numbers, so the table is read from libgpiod at import time and
nothing is typed in here. Needs libgpiod 2.x Python bindings (`import gpiod`).
"""
import glob
import re

import gpiod


def bcm_map():
    found = {}
    for path in sorted(glob.glob("/dev/gpiochip*")):
        if not gpiod.is_gpiochip_device(path):
            continue
        num = int(path.rsplit("gpiochip", 1)[1])
        with gpiod.Chip(path) as chip:
            for off in range(chip.get_info().num_lines):
                name = chip.get_line_info(off).name
                m = re.fullmatch(r"GPIO(\d+)", name or "")
                if m:
                    found[int(m.group(1))] = (num, off)
    return found


BCM = bcm_map()
