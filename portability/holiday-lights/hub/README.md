# Holiday lights hub

Terms: [docs/vocab.md](../../../docs/vocab.md). The **nonce** is a random number the box picks at each power-on; the **tag** is the 4-byte signature on each command; **MQTT discovery** is how Home Assistant finds a device without being told; **coalescing** means a newer slider value replaces an older one still waiting. 1 kB = 1,024 bytes.

A Python program that sits beside the gateway board on USB. It reads the box's status and events, signs commands, and shows the box in Home Assistant through MQTT discovery. It has run since 2026-11-29 on a small home server as a background service, with the box at a front door (`--port <the gateway's serial port> --key-file <key file> --mqtt <broker> --modes 25 --data <cache folder>`). The contract with the box is `../link/PROTOCOL.md`; the packet code for the box is in `../link/`.

## Score watcher (added 2026-11-29)

`--scores FILE` follows teams on ESPN's public team pages (`site.api.espn.com/apis/site/v2/sports/<sport>/<league>/teams/<id>`, no account): every 60 s, every 20 s while a game is live. When a watched team's own score goes up during a live game, the box flashes its colors for 25 s (`pal` plus `mode flash`; on firmware without the palette, a steady team color), then the look from before comes back. A person changing the look during the flash wins: no restore. The first reading of a game and finished games never flash. FILE is a JSON list of `{"name", "path", "abbr", "colors"}`.

## The cache (added 2026-11-29)

- **Coalescing.** A new `on`/`off`, `bright`, `color`, `mode` or `speed` replaces one of the same kind still waiting, so a phone slider or color wheel sends only its last value over the slow link. Songs, shows and `next`/`prev` are never dropped.
- **The wanted look** (power, brightness, mode, color, speed) is kept in `<data>/want.json`. With nothing waiting, the box's status is taken as the truth (a button on the box changes it). When the box restarts (new nonce, or first heard with under 2 minutes uptime), the hub sends the look back: the box itself forgets it at power-off.
- **Presets** in `<data>/presets.json`, starting from `DEFAULT_PRESETS`. Home Assistant gets a Preset select, a "New preset name" text, "Save look as preset" and "Delete selected preset" buttons, and a Speed slider (10 to 400). A preset whose mode the box's firmware lacks is not offered: `--modes N` says how many modes the firmware has (the default is all 25; use a smaller number for an older image).


## What is here

| File | What it is |
|---|---|
| `lights_hub.py` | The hub. Python 3.12 or newer, standard library only (pyserial only for a real serial port: `python3 -m pip install pyserial`). |
| `mqtt_min.py` | A small MQTT client on the standard library. |
| `test_hub.py` | 42 unit tests, including a byte-for-byte check of the Python packer against the C one. |
| `homeassistant/` | Four draft automations with placeholder entity ids; edit them to your own before use. |
| `../link/host/` | The C tests of the link code (`run.sh`). |
| `../gateway/lights_gateway.c` | The gateway firmware. See `../gateway/README.md`. |

## Run the tests

```bash
bash portability/holiday-lights/link/host/run.sh      # C link code: 93 checks
python3 portability/holiday-lights/hub/test_hub.py    # hub: 42 tests, builds the C vector helper itself
```

`test_hub.py` calls `link/host/run.sh --vectors`, which prints packed status, event and command packets and the result of `hl_link_accept` for a set of crafted packets. The Python packer and the Python model of the node must match them exactly.

## Run it without a radio

```bash
python3 portability/holiday-lights/hub/lights_hub.py --simulate
```

This runs a fake box and a fake gateway in virtual time, sends a scripted list of Home Assistant commands through the real signing and retry code, and prints what the box ran. With `--mqtt HOST[:PORT]` it keeps running in real time and publishes a second device named "Holiday lights (simulated)" to that broker (`--seconds N` stops it). The simulated box uses the tests' key, never a real one.

Real use (as at the door):

```bash
python3 lights_hub.py --port /dev/ttyACM0 --key-file KEYFILE --mqtt HOST[:PORT]
```

`KEYFILE` holds the 16-byte link key as 16 raw bytes or 32 hex characters and lives outside the repository. `--replay FILE` feeds receiver lines from a file. `--greet NAME` picks the preset shown for 60 s when someone walks up (default `Candy cane`, `''` for none). With `--mqtt`, the broker login comes from the environment variables `MQTT_USER` and `MQTT_PASSWORD` (none set means no login). `--mqtt-remove` takes the device out of Home Assistant.

## How it behaves

- **Receiving.** Lines are `pkt N len=L rssi=R status=0xSS data=<hex>`. Packets with a bad CRC status, the wrong length or a first byte other than `H` are counted and dropped. Repeats are dropped by `(type, nonce, seq)`, so the three copies of an event count once.
- **Sending.** The hub writes `cmd <hex of the whole command packet>`. One command is in flight at a time, so order holds. The counter is the larger of its own and the box's `last_ctr`, plus one. A command is done when a status shows `last_ctr` at or above it. With no confirmation after 2.5 s it is signed again with a new counter, up to three tries. `next` and `prev` are never repeated, because two copies would step twice. If the box restarts (new nonce), the waiting command is signed again for the new nonce.
- **Text allowed.** Only these lines pass: `on off next prev stop`, `mode <name or 0-24>`, `bright 0-100`, `color <rrggbb|off>`, `song n`, `show n`, `greet on|off`, `speed 10-400`. Anything else is refused before it is signed, because any client on the broker can publish to the raw command topic.
- **Light.** The effect list is the box's mode names (25 with `--modes 25`). Picking an effect sends `color off` then `mode <name>`, because a fixed color overrides the mode in the engine. Brightness maps 0 to 255 onto 0 to 100. A color sends `color rrggbb`. The state shown comes only from the box's status, never from what was asked.
- **Entities.** One device with a light, a song select, play and stop buttons, a "greet on approach" switch, "someone near" and "song playing" binary sensors, a lux sensor, a box event entity, and link health (online, last heard, signal in dBm from the receiver's `rssi=`, uptime, last command result).
- **Song select.** Choosing a song only picks it. The "Play song" button sends `song <n>`. The select follows the box when the box reports a different song.
- **Topics.** Under `holiday-lights/<id>/`: `set/light` (Home Assistant's JSON), `set/song`, `set/play`, `set/stop`, `set/greet`, and `set/command` for a raw line (used by the automations).

## Not done

- Run against a real Home Assistant and broker for one home only. The MQTT unit tests use a fake broker.
- The score watcher ran live only in tests with a fake feed; a real game has not been watched.
- The automations in `homeassistant/` are drafts with guessed entity ids; the ones that ran at the door were written for that house's Home Assistant and are not copied here.
- How Home Assistant reacts to a JSON light state with no `color` key (when no fixed color is set) was not checked. It may keep the last color.
- The "greet" switch is read back from status flags bit 4. Before the first status arrives it shows nothing known.
- The song select offers 8 tracks by default (`--songs N`); a box with the Audio pack has 9 tracks and prints the count at power-on. The track count is not in the protocol. The door box has no Audio pack.
- The hub does not set the box's clock or schedule. The protocol has no such command.
- How well retries behave on a lossy link, and whether 2.5 s is the right wait: one door, 72 commands in three tests (`../measurements/door-box-2026-11-29.md`).

## Live scores for the score-flash automation

The Home Assistant custom integration "TeamTracker" exists: https://github.com/vasqued2/ha-teamtracker (latest release v0.18.4, 2026-09-24, read on 2026-11-28). It uses ESPN's scoreboard data and makes one sensor per team. The state is `PRE`, `IN`, `POST`, `BYE` or `NOT_FOUND`. In `IN` and `POST` the attributes include `team_score` and `opponent_score` as integers, plus `team_abbr`, `team_colors` and `last_update`. The README says it refreshes about every 5 s during a game and every 10 min otherwise. NFL and NCAAF are both supported leagues. Not checked: ESPN's abbreviations for your teams (the draft uses placeholder sensor names `sensor.team_a` and `sensor.team_b`), and any of it on a running Home Assistant.

## The gateway

The gateway program, `../gateway/lights_gateway.c`, only passes packets: every packet it hears prints as a `pkt` line, and a `cmd` line whose bytes start `H` 2 and are 15 to 54 bytes long is sent at once (`tx sent len=N ok=0|1`). The box listens in 250 ms receive windows after each of its own sends, so the gateway must be able to send at any moment. It is deaf while it transmits (about 10 ms for the longest packet), which the box's triple event and the hub's retries cover.

## Things in PROTOCOL.md worth a second look

- Fixed 2026-11-28: status flags bit 4 now carries the greet setting, and the hub reads it back.
- A wrong-nonce command gets no answer, so the hub learns only from the next status. This is fine for the 10 s status but slow after a power cycle.
- A bad tag sets `last_result` to 3 on the box, so anyone with a radio can overwrite that field. It is cosmetic. If "last command result" shows 3 in Home Assistant, a packet with a wrong tag arrived; it does not mean your key is wrong.
- The tag is 4 bytes. Forging one by guessing needs about 2^32 tries over the air, which is slow (months even at a few hundred packets a second, more than this 50 kbps link carries), but not impossible for a patient neighbor.
- The counter stops at 0xFFFFFFFF until the next power-on. Not a practical limit.
