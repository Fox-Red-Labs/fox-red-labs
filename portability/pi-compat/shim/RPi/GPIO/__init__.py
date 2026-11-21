"""RPi.GPIO for the BeagleY-AI: TI's TI.GPIO with its pin table replaced.

TI.GPIO 2.1.0 ships an RPi.GPIO-compatible module whose J722S table was written for
TI's EVM. On the BeagleY-AI it drives the wrong line for BCM 7, 16, 22 and 24. This
shim rebuilds the table from the kernel's line names (beagley_pins.py) before TI.GPIO
reads it, then re-exports TI.GPIO unchanged. Put the shim folder first on PYTHONPATH.
"""
import sys

from beagley_pins import BCM

import TI.GPIO.gpio_pin_data as _d

# header pin number (BOARD mode) for each BCM number, from the Raspberry Pi 40-pin header
_BOARD = {2: 3, 3: 5, 4: 7, 14: 8, 15: 10, 17: 11, 18: 12, 27: 13, 22: 15, 23: 16, 24: 18,
          10: 19, 9: 21, 25: 22, 11: 23, 8: 24, 7: 26, 5: 29, 6: 31, 12: 32, 13: 33,
          19: 35, 16: 36, 26: 37, 20: 38, 21: 40}
_CHIPDIR = {1: "4201000.gpio", 2: "600000.gpio", 3: "601000.gpio"}
# (offset, chip, sysfs dir, BOARD, BCM, name, pwm sysfs dir, pwm id): keep TI's PWM columns
_old = {row[4]: row for row in _d.J722S_EVM_PIN_DEFS}
_rows = []
for bcm, (chip, off) in sorted(BCM.items(), key=lambda kv: _BOARD.get(kv[0], 99)):
    if bcm not in _BOARD or chip not in _CHIPDIR:
        continue
    pwm = _old.get(bcm, (None,) * 8)
    _rows.append((off, chip, _CHIPDIR[chip], _BOARD[bcm], bcm, "GPIO%d" % bcm, pwm[6], pwm[7]))
_d.J722S_EVM_PIN_DEFS[:] = _rows
_d.board_gpio_data[_d.J722S_EVM] = (_d.J722S_EVM_PIN_DEFS, _d.board_gpio_data[_d.J722S_EVM][1])

for _m in [m for m in sys.modules if m == "TI.GPIO" or m == "TI.GPIO.gpio"]:
    del sys.modules[_m]
from TI.GPIO import *  # noqa: E402,F401,F403
from TI.GPIO import VERSION  # noqa: E402,F401


import TI.GPIO.gpio as _g  # noqa: E402


def gpio_function(channel):
    """TI.GPIO 2.1.0 calls its own state dict as a function here (TypeError); gpiozero reads this."""
    info = _g._channel_to_info(channel)
    return _g._channel_configuration.get(info.channel, _g.UNKNOWN)


_add_event_detect = _g.add_event_detect


def add_event_detect(channel, edge, callback=None, bouncetime=None):
    """RPi.GPIO takes no bouncetime to mean no debounce; TI.GPIO rejects it. Use 1 ms."""
    return _add_event_detect(channel, edge, callback=callback, bouncetime=1 if not bouncetime or bouncetime < 1 else bouncetime)
