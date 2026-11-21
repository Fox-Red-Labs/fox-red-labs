# Goalie

Beach balls fly at you from the edges of the screen. Stop them with your hands or feet.

## On the board

| | Measured |
|---|---|
| Drawing, HDMI, pose on the C7x from a recorded clip, two people | 23.1 fps median, 20.2 lowest second, during play; pose 11.6 a second, model 61 ms (`../../bench/camgames/t3-goalie-2026-11-15.log`) |
| Drawing, HDMI, live USB camera | 29.9 fps median during play (capped at 30), pose 10.6 a second, model 59 ms; nobody stood in view, so the clip row is the one with two players to draw. No frames saved (`../../bench/camgames/t5-live-cam-2026-11-15.log`) |

Start it from the menu, or `sh run.sh` on the board (it finds the camera; with none it shows "Plug in the camera" and any button leaves). Hands up for a second, or A / Enter, starts; a session is 150 s, then the celebration. Hold Start + Select for the menu. One or two players; each gets their own balls in their own color.

## How it plays

- Each ball flies from an edge toward a spot the player can reach: near a hand (out to the side, up high) or, when the feet are in view, near a foot. A dashed ring shows where it will arrive and tightens as it comes.
- In the last 45 % of its flight, a hand or foot touching it saves it, even a hand that sweeps through it between two camera frames: a star, "SAVE!", confetti, the ball bounces away.
- A ball nobody touches drops into the net. No penalty; every third miss says "So close!".
- Gentle ramp over the session: flight time 3.0 s to 1.9 s, and from the middle on two balls at once per player.

## Needs a real camera and children to tune

- How far from the body the targets go (0.9 to 1.4 torso lengths for hands) and the touch pad (30 px at 1280 wide).
- The speed ramp for 5-year-olds against 9-year-olds.
- Feet: the camera has to see them; at 3 m the board's camera field of view decides it.

## Gotchas and fixes

| Symptom | Cause, fix |
|---|---|
| Frame rate fell during the session | A sprite per ball size and turn grew a cache of hundreds of resized pictures; balls are now drawn straight in. |
| Shadows floated in mid-air | Shadows now sit on the grass and come nearer with the ball. |
