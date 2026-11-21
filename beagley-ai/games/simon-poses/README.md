# Simon Says Poses

A big golden figure shows a pose. Copy it and hold it for half a second to win a star.

## On the board

| | Measured |
|---|---|
| Drawing, HDMI, pose on the C7x from a recorded clip, two people | 24.0 fps median, 20.8 lowest second, during play; pose 11.5 a second, model 61 ms (`../../bench/camgames/t3-simon-poses-2026-11-15.log`) |
| Drawing, HDMI, live USB camera | 29.9 fps median during play (capped at 30), pose 10.5 a second, model 59 ms; nobody stood in view, so the clip row is the one with two players to draw. No frames saved (`../../bench/camgames/t5-live-cam-2026-11-15.log`) |

Start it from the menu, or `sh run.sh` on the board (it finds the camera; with none it shows "Plug in the camera" and any button leaves). Hands up for a second, or A / Enter, starts; a session is 150 s, then the celebration. Hold Start + Select for the menu.

## How it plays

- Five poses in a shuffled order: arms up, a T, a star, hands on your head, one leg.
- A ring beside each player's head fills while they hold the pose; full is a star, confetti and a check mark.
- When every player in view has it, or after 9 s, the next pose comes. Anyone who did not get it sees "Good try!". Nobody is ever out.

## How a pose is matched

Joint angles from the keypoints (`players.seg_angle`: 0 points outward, 90 straight up), with wide tolerances:

| Pose | Checks |
|---|---|
| Arms up | upper arms 80 +/- 40 degrees, forearms 85 +/- 45 |
| T | upper arms 0 +/- 28, forearms 0 +/- 35 |
| Star | upper arms 40 +/- 28, forearms 40 +/- 38, thighs -62 +/- 17 (or the ankles spread wider than a torso length) |
| Hands on head | each wrist within 0.75 torso lengths of the nose and above the shoulder, elbows out |
| One leg | one ankle 0.3 torso lengths above the other, or a knee lifted near hip height |

Each target figure matches its own pose and no other, and a person standing with arms down matches none (`tools/tests/test_camgames.py`).

## Needs a real camera and children to tune

- The tolerances: wide on purpose for 5-year-olds; check that no pose is matched by just standing or walking.
- One leg depends on the camera seeing the ankles.
- The 9 s per pose and the 0.5 s hold.

## Gotchas and fixes

| Symptom | Cause, fix |
|---|---|
| The one-leg figure also matched the T | Its arms were drawn out to the side for balance; they are now lower. |
| The target figure cost several ms a frame | It is drawn once per pose into a sprite. |
