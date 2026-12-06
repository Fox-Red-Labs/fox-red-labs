# Door radar: run record, 2026-12-05

Two radar images ran on the same IWRL6432BOOST on a bench that day: the default build of `boards/iwrl6432boost/build.sh`, then the image that ran at the door. The door image tripped on every walk; the default build did not work as a door sensor. One run by one builder each. The raw console logs are not kept in this repository. Terms: [vocabulary](../../../docs/vocab.md).

Setup for every row: the radar upright on a bench, on USB power, its console read at 115200 baud; radar J2 pin 6 wired to the light box (LP-MSPM33C321A, J2 pin 11, PC16) and J2 pin 7 to its ground (J3 pin 22); the light box's console read at the same time. Both images were written through the probe with `iwrl6432boost/street/probe_flash/` (a dry run first).

## Default build (the SDK's radar configuration)

| What | Result | How |
|---|---|---|
| Write | `WRITER RESULT OK len=262532 crc=0x7ddea8fb` | The writer's last console line |
| Boot | Banner, then frames, with no host | 20 s of console after a reset |
| Console over 10 minutes | 46.8 to 47.8 kB a minute, no gap | Bytes counted each minute |
| Output raised | 3 times, each with a printed range of 0.0 m: once at power-up, twice in the 10 minutes | `near 1 r=0.0` lines; the light box logged `APPROACH near` for them |
| Output raised with a real range | 0 times | The same log; a person sat about 1 m in front for the first 45 s |
| Warning on the console | `Warning: Frame Time is not enough to transfer all the configured TLVs!!!` about 10 times a second | 6,014 lines in 10 minutes |

Limits: whether anyone walked toward the radar during the 10 minutes was not recorded, so this run does not show that a walk goes unseen. It shows that every trip came with a range of 0.0 m and that a seated person, who trips the door image at 1.1 m, did not trip this one. The cause was not looked for. The warning says the configuration's output does not fit in a 100 ms frame at 115200 baud (the SDK's file sets 1,250,000 baud, and the build leaves that line out).

## Door image, written back

| What | Result | How |
|---|---|---|
| Write | `WRITER RESULT OK len=262404 crc=0x44bd2434` | The writer's last console line |
| Console over 9.5 minutes | 57.6 to 63.6 kB a minute, no gap | Bytes counted each minute, until the radar was unplugged |
| Trips | 8, at 1.0 to 3.4 m (1.2, 3.4, 1.1, 1.1, 1.1, 1.9, 2.2, 1.0) | `near 1 r=<m>` lines; walks toward the radar across a room, and movement at the bench |
| Trips the light box logged | 8 of 8 | `APPROACH near` lines on the light box's console |
| Through the box lid | Tripped at 1.9 m and 2.2 m with the plastic lid held 1 to 2 cm in front of the antennas | Two walks, the same lines |
| Light box restarts | 0 in 30 minutes | No banner on its console |

Limits: the ranges are the radar's own printed values; no tape measure was used, so they are not a detection limit (the image's limit is 4.0 m). The earlier stalls came after a longer time than 9.5 minutes, so this run does not close them. The level on radar J2 pin 6 was not metered.

## Light box on the porch: 15 restarts in the first 25 minutes after power-on, then 5 h 17 min with none

The light box restarted 15 times from 14:34 to 14:56, in the 25 minutes after it was powered on at the porch at 14:30:53, and not once in the next 5 h 17 min. The radar ran the door-approach image. What powered the board, the 12 V to 5 V USB converter in the box or the USB power bank seen in the 2026-11-30 photos, was not recorded. Everything below is read from the hub's log on the home server; nobody watched the box. The box picks a nonce, a random number, at power-on and reports it, so the hub logs `node restarted (new nonce)` once per box start.

| What | Result | How |
|---|---|---|
| Box restarts, 14:34 to 14:56 | 15, after the power-on at 14:30:53 | `node restarted (new nonce)` lines |
| Commands lost in that time | 2 `off` commands, both at 14:41 | `lost (no confirmation after 3 tries)` lines |
| Box restarts, 14:56 to 20:13 | 0 in 5 h 17 min | No `node restarted` line up to the last line of the log |
| Walk-up events at the hub | 6 (16:55, 18:03, 19:48, 19:49, 19:51, 20:12) | `greet: on, color off, mode candy` lines |

Limits: by the firmware's design (a new nonce only at power-on, no watchdog, no self-reset), each restart is a power loss or a reset at the board; that is inferred, not measured. The cause was not found, and what changed at 14:56 is not known. Whether each walk-up event was a person was not recorded. The 30 minutes with no restart on the bench, on USB power (the table above), is too short to compare with 5 h 17 min.
