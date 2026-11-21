"""Pop the bubbles' sounds: five pop notes on a pentatonic scale (any order of pops sounds nice) and a fanfare at every
tenth pop. The synth and the player live in ../common/sound.py since 2026-11-15."""
import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from common import sound as _s  # noqa: E402

SR = _s.SR
NOTES = _s.PENTA
pop, fanfare, write_wav = _s.pop, _s.fanfare, _s.write_wav


def Sound(mute=False):
    bank = {("pop", i): _s.pop(f) for i, f in enumerate(NOTES)}
    bank[("party", 0)] = _s.fanfare()
    return _s.Sound(bank, mute, prefix="bubbles-snd-")
