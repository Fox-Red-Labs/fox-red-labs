# Freeze Dance

Dance while the music plays. When it stops, freeze like a statue until it starts again.

## On the board

| | Measured |
|---|---|
| Drawing, HDMI, pose on the C7x from a recorded clip, two people | 23.7 fps median, 19.0 lowest second, during play; 26.4 on the celebration; pose 11.5 a second, model 61 ms; 960x540 scaled to the TV (`../../bench/camgames/t3-freeze-dance-2026-11-15.log`) |
| Drawing, HDMI, live USB camera | 29.8 fps median during play (capped at 30), pose 10.6 a second, model 59 ms; nobody stood in view, so the clip row is the one with two players to draw. No frames saved (`../../bench/camgames/t5-live-cam-2026-11-15.log`) |

Start it from the menu, or `sh run.sh` on the board (it finds the camera; with none it shows "Plug in the camera" and any button leaves). Hands up for a second, or A / Enter, starts; a session is 150 s, then the celebration (hands up or A to play again, B to finish). Hold Start + Select for the menu. One or two players: the one on the left is player 1 (orange).

## How it plays

- Music (made at start-up, three loops) plays for 5 to 10 s. Dancing fills a ring over each player's head; a full ring is a star.
- The music stops: "FREEZE!", an icy rim and snow. After 0.9 s each player's pose is their statue.
- Moving away from the statue by more than 0.15 torso lengths makes their figure wobble like jelly, with "Wobble!" and a boing. They can wobble again after a second.
- A player who stays still for the whole freeze gets a statue star. Nobody is ever out.

## The freeze threshold

Measured on a recorded clip of a child and an adult playing (`../../bench/camgames/motion_noise.py`, log `../../bench/camgames/motion-noise-mac-2026-11-15.log`). The game compares a 3-frame median pose with the statue pose, which cancels most of the model's frame-to-frame jitter:

| Sample | Distance from the pose 1 s earlier, torso lengths |
|---|---|
| One frame shown again and again with fresh noise (a perfectly still person) | median 0.012, max 0.061 |
| Moving people in the clip | 5th percentile 0.156, median 0.45 |

The threshold is 0.15. Speed per frame did not separate them (still: median 0.26 torso lengths a second, moving: 0.78), so it is used only for the dance meter (above 0.45, generous on purpose: the meter is a reward).

## Needs a real camera and children to tune

- The threshold: a real child "frozen" sways more than a re-noised still frame. If statues wobble too often, raise `WOBBLE_DEV` in `freeze_dance.py`; if wiggles go unnoticed, lower it.
- The grace time after the music stops (0.9 s) and the freeze length (2.4 to 3.6 s after the grace).
- The dance meter rate (a star every 2 to 4 s of dancing).
- Sound on the TV: tests ran muted; `aplay` on the board is the player.

## Gotchas and fixes

| Symptom | Cause, fix |
|---|---|
| Statues wobbled from model jitter in the first version | Speed between two frames is noisy; now the median of 3 frames is compared with the statue pose. |
| The icy rim cost a lot when it was a smooth fade | It is now drawn shapes (icicles, rim, snowflakes) with hard edges. |
