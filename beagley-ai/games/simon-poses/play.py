#!/usr/bin/env python3
"""Simon Says Poses: a camera game for the BeagleY-AI TV box (kids about 5 to 9, one or two players). See README.md.

  Mac, a recorded clip:      python3 play.py --pose cpu --cam clip.mp4
  Mac, webcam:               python3 play.py --pose cpu --cam 0
  No camera, scripted:       python3 play.py --pose demo
  BeagleY-AI, on the TV:     sh run.sh          (pose on the C7x, HDMI through GStreamer kmssink)
Keys: Enter/Space or pad A start, Esc or pad B back, m mute, d debug, q quit. Hold Start + Select 2 s for the menu.
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, ".."))
sys.path.insert(0, HERE)
from common import app  # noqa: E402
from simon_poses import SimonPoses  # noqa: E402

if __name__ == "__main__":
    sys.exit(app.run(SimonPoses, doc=__doc__))
