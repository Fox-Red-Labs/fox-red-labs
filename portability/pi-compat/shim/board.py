"""Adafruit Blinka `board` module for the BeagleY-AI (Raspberry Pi 40-pin names).

Blinka 10.2 detects the board (BEAGLEY_AI) but has no board file for it, so
`import board` raises NotImplementedError. This module takes its place: it forces
Blinka's AM625X chip support (same K3 gpiochip layout, header I2C is /dev/i2c-1 on
gpiochip1 lines 17 and 18 as on the BeaglePlay QWIIC port), and defines D2 to D27
from the kernel's line names (beagley_pins.py). Put this folder first on PYTHONPATH.
"""
import os

os.environ.setdefault("BLINKA_FORCECHIP", "AM625X")
os.environ.setdefault("BLINKA_FORCEBOARD", "BEAGLE_PLAY")

from adafruit_blinka.microcontroller.generic_linux.libgpiod_pin import Pin  # noqa: E402
from beagley_pins import BCM  # noqa: E402

for _n, _cl in BCM.items():
    globals()["D%d" % _n] = Pin(_cl)

import importlib  # noqa: E402

_p = importlib.import_module("microcontroller.pin")

# Blinka numbers this port i2c-5 (BeaglePlay); on the BeagleY-AI the header is /dev/i2c-1
_p.i2cPorts = ((1, Pin((1, 17)), Pin((1, 18))),)

SDA, SCL = D2, D3
MOSI, MISO, SCLK, CE0, CE1 = D10, D9, D11, D8, D7
TX, RX = D14, D15
SCK = SCLK


def I2C():
    import busio
    return busio.I2C(SCL, SDA)
