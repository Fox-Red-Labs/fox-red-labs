# Jump & Duck

Your runner races along a track. Jump over the hurdles and duck under the flag lines.

## On the board

| | Measured |
|---|---|
| Drawing, HDMI, pose on the C7x from a recorded clip, two people | 26.6 fps median, 25.2 lowest second, during play; pose 11.6 a second, model 61 ms (`../../bench/camgames/t3-jump-duck-2026-11-15.log`) |
| Drawing, HDMI, live USB camera | 29.8 fps median during play (capped at 30), pose 10.2 a second, model 61 ms; nobody stood in view, so the clip row is the one with two players to draw. No frames saved (`../../bench/camgames/t5-live-cam-2026-11-15.log`) |

Start it from the menu, or `sh run.sh` on the board (it finds the camera; with none it shows "Plug in the camera" and any button leaves). Hands up for a second, or A / Enter, starts. Then everyone stands still for 3 s ("Stand still! Let me see how tall you are"); the clock waits until the whole upper body is in view. A session is 150 s, then the celebration. Hold Start + Select for the menu.

## How it plays

- One player gets one big lane; two players get two lanes, each with their own runner. Both lanes get the same obstacles.
- Jump: the hips and shoulders rise more than 0.15 torso lengths above the standing height. Duck: the head drops more than 0.35 torso lengths (or the shoulders more than 0.3).
- An obstacle counts when the right move happened from 0.7 s before it reaches the runner to 0.3 s after. Cleared: a star. Not cleared: the runner bonks it softly, it tumbles away, "Oops!". Nobody is ever out.
- The runner follows the player's own jump height and squashes when they duck. The track speeds up gently.
- Heights are in torso lengths, so a small child and a parent play the same game. The standing height follows the player slowly while they stand, and is measured again if they step much closer or farther. A second player who arrives later is measured from their first second in view.

## Needs a real camera and children to tune

- The jump threshold against how high small children really jump, and the duck threshold against how low they squat.
- The timing window (0.7 s before, 0.3 s after) with the camera's real delay.
- The 3 s stand-still step with children who will not stand still.

## Gotchas and fixes

| Symptom | Cause, fix |
|---|---|
| Runners too small to read at 3 m | Lanes and runners scaled up (1.35x for one player). |
