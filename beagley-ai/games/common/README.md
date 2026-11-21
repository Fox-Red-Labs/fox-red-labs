# Camera games: shared code

Everything the BeagleY-AI camera games share: `../pop-the-bubbles`, `../freeze-dance`, `../goalie`, `../simon-poses` and `../jump-duck`. Moved out of Pop the Bubbles on 2026-11-15; Pop the Bubbles keeps thin `pose.py`, `display.py` and `sound.py` files that load these.

| File | Does |
|---|---|
| `pose.py` | Camera or clip in, people out: TI's YOLOX-pose model (ONR-KD-7060) on the C7x through onnxruntime's TIDL provider (`tidl`), on a CPU (`cpu`, a Mac), or scripted bodies (`demo`). For `cpu` and `tidl` the camera and the model run in a child process (`PoseProcess`). `find_camera()` finds the USB camera. |
| `players.py` | Up to two players in fixed slots (left one starts as player 1), smoothed keypoints, torso length, motion speed, `pose_dev` (distance from a held pose), `seg_angle` (limb angles), `body_from_angles` (a model body for scripts, tests and target poses). |
| `app.py` | The frame of every new game: start screen (hands up for 1 s, or A / Enter), 3-2-1 or a 3 s "stand still", a timed session (150 s), the celebration, the "Plug in the camera" screen, logging, screenshots. A game subclasses `Game`. |
| `gfx.py` | Text sprites (Pillow, Liberation Sans Bold on the board), sprite blits, panels, stars, particles, the body figure (`draw_puppet`). |
| `sound.py` | Sine-wave and noise sounds and a generated music loop; plays them with `aplay` on the board, `afplay` on a Mac. |
| `inputs.py` | Pad and keyboard buttons through Linux evdev, without grabbing, so `homekey.py` still sees Start + Select. |
| `display.py` | Where frames go: a window, GStreamer kmssink (the TV), an MJPEG browser stream, a file, or nowhere. |

## Speed on the board (BeagleY-AI, four A53 cores)

| Change | Before | After | Log |
|---|---|---|---|
| Camera and model in a child process instead of a thread | Freeze Dance 11.8 fps on HDMI (drawing thread waiting on Python's interpreter lock) | 15.8 fps | `../../bench/camgames/t3-freeze-dance-1280-2026-11-15.log` |
| Draw at 960x540 and let the display hardware scale it; packed BGR to kmssink, no mode change | HDMI push 13 ms a frame at 1280x720 | 2.9 ms | `../../bench/camgames/t4-display-2026-11-15.log` |
| Body figure drawn straight into the frame, limbs as polylines, only the outer layer anti-aliased | 12.5 ms a figure | 6.6 ms | `../../bench/camgames/puppet-bench-board-2026-11-16.log` |
| Text and hard-edged sprites with three alpha levels (copy, 50/50, skip) in OpenCV | 4.9 ms for a title | 2.7 ms | same |
| Particles in numpy arrays, one fillPoly per colour | about 5 ms a frame | under 1 ms | profile in the same session |

## Gotchas and fixes

| Symptom | Cause, fix |
|---|---|
| Drawing in a patch and blending it back was slower than drawing straight in | Whole-patch pixel work costs about 10 ns a pixel per OpenCV operation on the A53s; a 300x400 blend is 3 ms. Draw only the pixels you need. |
| `cv2.multiply(..., scale=1/255)` slow | It takes a float path; a saturating multiply is 5x faster. Blits avoid it for hard-edged sprites. |
| AppleDouble `._*.py` files broke `compileall` on the board | `COPYFILE_DISABLE=1 tar --no-xattrs` in `../../bench/camgames/t1-deploy.sh`. |
| A stray `aplay` kept playing music after the menu stopped a game | SIGTERM now raises SystemExit, so the cleanup stops the music and releases the camera. |
| Live camera pictures | Never saved: `--shots` refuses a live camera; screenshots come from recorded clips or scripted bodies only. |
