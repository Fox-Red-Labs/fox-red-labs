#!/usr/bin/env python3
"""Does the game's TV output keep frames it cannot show? Runs on the board, with the menu stopped.

  disp_leak.py [SECONDS] [FPS]

Pushes plain 960x540 frames through the game's own GstKms display (common/display.py) at FPS and prints, once a second,
this process's resident memory and the bytes waiting in the appsrc queue. It stops by itself if memory passes 400 MB.
CAMGAMES_GST_MODESET=1 selects the display's older mode-setting path, to compare.
"""
import os
import sys
import time

sys.path.insert(0, "/root/gamestream/camgames")
import numpy as np                      # noqa: E402
from common import display              # noqa: E402

secs = float(sys.argv[1]) if len(sys.argv) > 1 else 10
fps = float(sys.argv[2]) if len(sys.argv) > 2 else 20


def rss():
    for ln in open("/proc/self/status"):
        if ln.startswith("VmRSS"):
            return int(ln.split()[1]) // 1024


d = display.GstKms(960, 540)
f = np.zeros((540, 960, 3), np.uint8)
t0 = tn = time.time()
n = 0
while time.time() - t0 < secs:
    f[:] = (n * 3) % 255
    d.show(f)
    n += 1
    if time.time() >= tn:
        tn += 1
        print("%4.1f s  frames %4d  rss %4d MB  queued %d bytes" % (time.time() - t0, n, rss(), d.src.get_property("current-level-bytes")), flush=True)
        if rss() > 400:
            print("stopping: memory passed 400 MB")
            break
    time.sleep(max(0, t0 + n / fps - time.time()))
d.close()
