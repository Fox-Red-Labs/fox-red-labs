#!/usr/bin/env python3
"""Run a camera game unchanged and record every frame's time.

  frame_run.py GAME_DIR OUT.csv [play.py arguments]

It wraps the game's display so each call to show() is timed; the game's own files are not edited. OUT.csv gets one line
a frame: start of show() and its end, seconds on the monotonic clock. A second file, OUT.csv.pose, gets one line a
second: pose rate and model time as the game sees them. Runs on the board.
"""
import os
import sys
import threading
import time

frames, workers = [], []


def main():
    gd, out, args = os.path.abspath(sys.argv[1]), sys.argv[2], sys.argv[3:]
    os.chdir(gd)
    sys.path.insert(0, gd)

    import display
    import pose
    import play
    _make, _worker = display.make, pose.make_worker


    def make(*a, **k):
        d = _make(*a, **k)
        show = d.show

        def timed(frame):
            t0 = time.monotonic()
            show(frame)
            frames.append((t0, time.monotonic()))
        d.show = timed
        return d


    def make_worker(*a, **k):
        w = _worker(*a, **k)
        workers.append(w)
        return w


    def pose_log():
        with open(out + ".pose", "w") as f:
            while True:
                time.sleep(1.0)
                for w in workers:
                    f.write("%.3f %.2f %.2f\n" % (time.monotonic(), w.fps, w.infer_ms))
                f.flush()


    display.make, pose.make_worker = make, make_worker
    threading.Thread(target=pose_log, daemon=True).start()
    try:
        play.main(args)
    finally:
        with open(out, "w") as f:
            f.write("show_start_s,show_end_s\n")
            for a, b in frames:
                f.write("%.6f,%.6f\n" % (a, b))


if __name__ == "__main__":      # the pose child is spawned and imports this file again: it must not start a second game
    main()
