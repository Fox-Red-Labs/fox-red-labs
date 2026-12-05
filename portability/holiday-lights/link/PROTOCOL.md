# Lights link: packets between the light box and the gateway

This file is the contract: the node code, the gateway and the hub all follow it.

## Who talks

| End | Hardware | Job |
|---|---|---|
| Node | LP-MSPM33C321A hosting a BP-CC1407P-9-FE | Runs the lights and the music. Listens in 250 ms receive windows (it is on wall power). |
| Gateway | LP-CC1354P10-1 on USB | Passes packets between the radio and a serial port. |
| Hub | A Python program beside the gateway | Signs commands, reads status, talks MQTT to Home Assistant. |

## Radio

The `gfsk50` profile already used in this repo: 2-GFSK, 50 kbps, 25 kHz deviation, 4-byte preamble, sync word 0x930B51DE, 1-byte length field, no whitening, the radio's CRC. One fixed channel at 915 MHz. Transmit level: the gateway sends at 10 dBm since 2026-11-29 and the box since the image of 2026-11-30 (both were -5 dBm; at -5 dBm 2 of 21 commands were lost in a small test at the door, see `../measurements/door-box-2026-11-29.md`). 915 MHz is the 902 to 928 MHz band of the Americas; check your region's band and power limit before copying the level, and use the matching variant of the radio board.

## Packets

All numbers are little endian. Byte 0 is `H` (0x48) and byte 1 is the type.

### Type 1, status (node to gateway), 24 bytes

Sent every 10 s, and at once after an accepted command or a change made at the box.

| Offset | Size | Field |
|---|---|---|
| 0 | 1 | `H` |
| 1 | 1 | 1 |
| 2 | 2 | `seq`, counts every packet the node sends |
| 4 | 4 | `nonce`, a random number drawn at each power-on |
| 8 | 4 | `last_ctr`, the counter of the last command accepted since power-on (0 if none) |
| 12 | 1 | `flags`: bit 0 lights on, bit 1 a song is playing, bit 2 someone is near, bit 3 a fixed color is set, bit 4 an approach starts a song (greet) |
| 13 | 1 | `mode`, the engine's mode number |
| 14 | 1 | `bright`, 0 to 100 |
| 15 | 3 | `r`, `g`, `b` of the fixed color (0 when none) |
| 18 | 1 | `song`, the track playing or last played |
| 19 | 2 | `lux`, light level in lux, 0xFFFF when there is no sensor |
| 21 | 1 | `last_result`: 0 none yet, 1 ok, 2 the command text was refused, 3 bad tag, 4 old counter |
| 22 | 2 | `uptime_min`, minutes since power-on, stops at 65535 |

### Type 2, command (gateway to node), 15 to 54 bytes

| Offset | Size | Field |
|---|---|---|
| 0 | 1 | `H` |
| 1 | 1 | 2 |
| 2 | 4 | `nonce`, copied from the node's latest status |
| 6 | 4 | `ctr`, higher than every counter used with this nonce |
| 10 | n | `text`, 1 to 40 bytes of ASCII with no line end: one command line |
| 10 + n | 4 | `tag`, the first 4 bytes of SipHash-2-4 over bytes 0 to 9 + n, with the 16-byte link key |

The node accepts a command only when the tag is right, the nonce is its own and the counter is higher than `last_ctr`. It then runs the text and answers with a status. A command with a wrong nonce or tag changes nothing.

Command text is either a line for the light engine (`mode colors`, `color ff8000`, `bright 60`, `on`, `off`, `next`: the same lines the serial port takes) or one of the box's own:

| Text | Does |
|---|---|
| `song <n>` | Plays track n with its light show |
| `stop` | Stops the song and goes back to the lights' mode |
| `show <n>` | Runs light show n without sound (for music from another speaker) |
| `greet on` / `greet off` | Lets an approach start a song, or not |

### Type 3, event (node to gateway), 12 bytes

| Offset | Size | Field |
|---|---|---|
| 0 | 1 | `H` |
| 1 | 1 | 3 |
| 2 | 2 | `seq` |
| 4 | 4 | `nonce` |
| 8 | 1 | `event`: 1 someone came near, 2 they left, 3 the button changed the mode, 4 a song ended |
| 9 | 1 | `arg`: for 3 the mode, for 4 the track |
| 10 | 2 | `lux` |

An event is sent three times, 150 ms apart; the hub drops repeats by `seq`.

## The key

16 random bytes in a file outside the repository, as 16 raw bytes or 32 hex characters, read by the node's `build.sh` and by the hub. Tests use the key 00 01 02 ... 0f. Nothing in this folder holds a real key.

## What this does not do

No encryption: anyone with a radio can read status and events. The tag stops someone else from changing the lights. A recorded command cannot be replayed once a later one was accepted, because the counter must rise; the nonce also changes at power-on. A command recorded but never delivered could still be sent later if no newer one went in between; the box has no clock to expire it.
