# Matter over S1G Thread: a light on the CC1354P10, paired and controlled end to end

Two CC1354P10 kits and a Linux computer that together run Matter over S1G (sub-1 GHz) Thread. One kit is the radio of an OpenThread border router on the computer. The other runs TI's Matter lighting app on the S1G radio driver of this repository. The border router is the one in [`border-router/`](../border-router/README.md) beside this folder. One script forms the network, lets the light join, pairs it with `chip-tool` and switches it on and off, all over the S1G radio.

```text
 chip-tool -- otbr-agent (Linux) --USB serial, Spinel-- [ kit 1: ot-rcp ] ~~ S1G Thread ~~ [ kit 2: Matter light ]
```

By rupolom. Built with AI assistance (Claude from Anthropic); noted for anyone who builds on this later.

This is not a TI release, not a certified Matter or Thread product, and not standard Thread: the radio setting is the one described in [`cc1354p10/subghz/`](../README.md). A phone's usual way of pairing, over Bluetooth, hands the light the home's 2.4 GHz Thread network, which this radio cannot join. Pairing from a phone over the network was not tried.

## Known limitations

- The light carries test credentials: the Matter SDK's test attestation certificate and test passcode, and a bootloader image signed with the key that ships in TI's Matter release. Use it on a bench.
- The joiner code is built into the image and is the same for every kit flashed with it. A product would give each device its own.
- Pairing is over the network only. Bluetooth LE stays compiled in, because TI's Matter platform for this chip does not link without it, but this folder never opens a Bluetooth pairing window. Long-pressing BTN-2 is TI's own way to start Bluetooth advertising; it was not tried here.
- TI's release notes for `matter-v1.5-ti-1.1` do not list the CC1354P10 as a supported device.
- The border router has no uplink here: the script gives it a dummy network interface inside a private namespace. Reaching the light from a home network was not tried.
- `pair-light.sh` makes a new network each time and takes it down at the end, so it cannot show a paired light returning to its network after a restart. That was measured with a bench version of the script that is not in this folder; see "After a restart" under Results. Every restart there was a pin reset; a cold power-up was not tried.
- No external antennas were fitted; the results show function, not range.
- `build.sh` also takes `--board 6`, for the LP-EM-CC1354P10-6. This folder's light was neither built nor run for it.

## Files

| File | What it is |
|---|---|
| `build.sh` | Builds the light, and `chip-tool`, from your checkout of TI's Matter release without changing that checkout |
| `pair-light.sh` | The end-to-end run: border router, join, pairing, on and off |
| `platform/apply.py` | Puts the S1G layer into the (overlaid) Matter tree |
| `platform/000*.patch` | Three patches: two for faults in TI's build, one that adds the S1G radio option |
| `platform/subg_provision.*` | Joins the network with the joiner code, then opens the Matter window on the network |
| `platform/subg_platform.gni`, `make-subg-syscfg.py`, `openthread-core-subg-matter-wrapper.h` | SysConfig and OpenThread settings of the S1G build |
| `platform/make-flash-hex.py` | Makes the files to flash |
| `platform/LICENSE`, `platform/NOTICE` | The Apache-2.0 text and the Matter SDK's notice, both unchanged from `matter-v1.5-ti-1.1` |
| `RESULTS-ROWS.csv` | The measured rows, in the lab's results columns. The test names `matter_joined_s` and `matter_check_ms` are this folder's own; `boot_alive_pct` and `flash_keeps_ccfg` are those of the Bluetooth LE folder's rows |
| `run-log-2026-12-21.txt` | The output of the 13 runs and the restarts behind the rows |
| `run-log-2026-12-22.txt` | The output of the runs in which the paired light was restarted |

The radio driver is not copied here. `build.sh` takes `ot-ti-subg/radio_subg.c` and `openthread-core-subg-config.h` from the folder above.

## Build

For Linux or WSL (GNU tools, no root). Clone this repository inside Linux or WSL. Needs:

- TI's Matter release `matter-v1.5-ti-1.1`, commit `5cff9d3ab45c`, with its submodules and tools, about 16 GB:

      git clone --depth 1 --branch matter-v1.5-ti-1.1 https://github.com/TexasInstruments/matter.git ~/matter-ti
      cd ~/matter-ti
      python3 scripts/checkout_submodules.py --shallow --platform cc13xx_26xx --jobs 8
      bash -c 'source scripts/bootstrap.sh -p none,ti'

- SysConfig 1.27.0 in `~/ti/sysconfig_1.27.0`; Linux 5.11 or later, with `unshare` (util-linux) and `ip` (iproute2): the scripts use private namespaces and an overlay mount instead of root. That was tried on Ubuntu 20.04.2 under WSL2 (kernel 6.18) only. A system that restricts user namespaces for ordinary users will stop them; newer Ubuntu releases are reported to do so through AppArmor, which was not tried;
- CMake 3.21 or later on the path: TI's SDK libraries are built with it, and Matter's build only prints `EXEC FAILED` and carries on when it is missing (`build.sh` stops on that);
- the border router, built with `../border-router/build-otbr.sh`.

Then, with a joiner code of your choice (6 to 32 digits and capital letters, no I, O, Q or Z):

    ./build.sh light --joiner <code>
    ./build.sh chip-tool

The tested image was built from a checkout the author made with the commands above on 2026-12-05, with a standalone Python 3.12 first on the path (the bootstrap needs a Python that has `venv`). They were not run again from nothing.

Matter's own build installs its pinned Python packages from PyPI into the build folder the first time.

Kit 1 needs the driver folder's `ot-rcp`: `bash ../build-ot-ti.sh --subg LP_EM_CC1354P10_1`.

## Flash

`build.sh` writes two files to `out/`:

| File | Holds |
|---|---|
| `light-1-blank-settings.hex` | Bootloader, app, and an erased settings area: the light starts with no network and no Matter fabric. Use this one first |
| `light-1.hex` | Bootloader and app. It holds nothing for the settings area (0xF8800 to 0xFE7FF), so a paired light stays paired: 3 of 3 writes over a paired light left its network, pairing and on/off state in place |

A rebuild of the same files gives other hashes: the build time is in the image, and its hash and signature follow from it. Two such builds differed in 105 bytes, all in those three places.

Neither file holds a customer configuration (CCFG), so writing them leaves the chip's own as it is, the serial bootloader setting included. Write them with a tool setting that erases only the sectors being written (UniFlash: "Necessary Sectors Only"), and do not erase the whole chip. Before the first write, read the chip's main flash and CCFG to files and keep them.

    dslite.bat --config=<the kit's .ccxml> -f -v light-1-blank-settings.hex

## Run

    ./pair-light.sh --radio /dev/ttyACM0 --joiner <code> --passcode <number>

The light prints its passcode at start, on the kit's serial port at 115200 baud. Its buttons are TI's: BTN-1 on, BTN-2 off, BTN-1 held for a second for a factory reset. Add `--cca -60` for kits on one bench: at the driver's default of -80 dBm the author's kits lost pings (see the known limitations of the driver folder). It sets the clear-channel threshold of kit 1 only; the light keeps the default. The script starts a new network each time, so give it a light with blank settings.

The light tries to join as soon as it starts. If the network is not up by then, its serial port prints `subg: joiner failed (23), retry in 15 s`, and it tries again 15 seconds later. That line is not a fault: 23 is OpenThread's "not found", and it came once in each of the author's runs, because the light was reset a few seconds before the script started. A light started once the script says it is waiting should join at the first try; that was not tried.

## Results

Measured on 2026-12-21 by the author on two LP-EM-CC1354P10-1 kits a few centimetres apart, without antennas; not repeated on the lab's bench. Kit 1 ran the `ot-rcp` image of the border router's results, kit 2 `light-1-blank-settings.hex` (sha256 starts `d81f9e692394`), and `otbr-agent` and `chip-tool` ran in Ubuntu under WSL2. Before each run the light was written fresh and both kits were reset. After that image was built, `platform/apply.py` got two more changes: one for Windows line ends, and new wording in a comment it writes. The two builds compared under Flash are the ones before and after the first.

**All 13 runs passed, and all 520 commands were confirmed.** No run was repeated. A run passes when the light has joined, is paired and has confirmed every command. Lost pings do not fail a run (none were lost), and after a command that fails the script carries on and fails the run at the end.

| | `--cca -60` on kit 1 only, 12 runs | Default threshold (-80 dBm) on both kits, 1 run |
|---|---|---|
| Network formed after | 8 to 10 s | 9 s |
| Light joined and registered after | 40 to 42 s | 42 s |
| Pings, 5 per run | 60 of 60, 47 ms | 5 of 5, 144 ms |
| Paired in | 13.1 s (12.5 to 20.4 s) | 18.0 s |
| On and off commands confirmed | 510 of 510 | 10 of 10 |
| One command and its check | 7.8 s (7.0 to 15.3 s) | 13.5 s |

The first two rows count from the start of the script, and the join includes the light's failed first try and its 15-second wait. Pings, pairing and command times are medians over the runs; a run's own value is an average for pings and commands. The single run at the default threshold is one observation, not a comparison.

**The command time is not the light's reaction time.** The script switches the light and then reads its state back, each with a newly started `chip-tool` that sets up a new secure session, and the time covers both.

Eleven of the twelve runs sent 10 commands and one sent 400 over 52 minutes, at 7.8 s each. Nine of the eleven short runs averaged 7.0 to 7.9 s per command; the other two averaged 11.3 and 15.3 s. No command failed in them, and the cause was not looked into.

Restarts: after 10 of 10 pin resets the paired light printed `Server Listening`, 3.8 to 3.9 s after the reset, with no fault text. An earlier set of ten also started every time, after 3.1 to 3.3 s; the difference was not looked into. Its border router was off, so this shows that the light starts, not that it returns to its network; for that see "After a restart" below.

The light's CCFG, read back after the last of the 13 writes, was equal to the copy read before the first. It was equal again after the 10 writes of 2026-12-22.

The app is 840,272 bytes of flash and 188,400 bytes of static RAM, without the bootloader and the settings area.

### After a restart

Measured on 2026-12-22 with the same kits, images and programs. A bench version of `pair-light.sh`, not in this folder, runs the same lines up to pairing and then keeps the network up. In each step it sets the light on or off and reads that back, the light's kit is reset by its reset pin, the script pings the light until it answers, reads its state with `chip-tool`, then switches it the other way and reads that back. Each of the four runs started with a freshly written light and a new network.

**The light returned to its network after 33 of 33 resets**, with its pairing and its on/off state, and took a new command every time. Its serial output said `subg: Thread network stored, joiner not needed` each time, and no new join try was seen.

| Run | What was done to the paired light | Returned | Ping answered after | State read after |
|---|---|---|---|---|
| Restarts, `--cca -60` on kit 1 | pin reset, 20 times | 20 of 20 | 4.5 s (3.3 to 5.1 s) | 8.5 s (7.2 to 9.5 s) |
| Restarts, default threshold (-80 dBm) on both kits | pin reset, 5 times | 5 of 5 | 4.6 s (3.5 to 4.7 s) | 9.0 s (7.6 to 9.1 s) |
| Image rewritten | `light-1.hex` written over it, then a pin reset, 3 times | 3 of 3 | 19.4, 17.6 and 8.0 s | 23.1, 21.4 and 12.4 s |
| Border router outage | border router program stopped, light reset, program started again 22 to 25 s later, 5 times | 5 of 5 | 25.8 s (18.1 to 31.7 s) after the program's restart | 44.7 s (34.4 to 50.0 s) after it |

Times are medians with the range, counted from the pin reset in the first three rows. The script pings about once a second, so a ping time can be about a second late. The read time includes the start of `chip-tool` and a new secure session; every read worked at the first try.

- **Restarts.** The `Device Role: ROUTER` line was read 3.6 to 4.0 s after the reset in 9 of the 10 restarts where it was caught, and after 9.5 s in the other, where the light had answered a ping 3.3 s after the reset. It did not have to join again. The run at the default threshold is one observation, not a comparison.
- **Image rewritten.** `light-1.hex` was written with a tool setting that erases only the sectors being written. It is the same build as the app already on the kit, so this shows that writing the app leaves the settings area alone. It is not an update to another app version and not one over the air. After the first two writes the light came back as a child (16.5 and 16.0 s after the reset); a router line was read once after that, 21.1 s after the first of the two resets. The light is halted for the two and a half minutes of a write, and what the border router does with it in that time was not looked into.
- **Border router outage.** Only the program on the computer was stopped and started; kit 1 was not reset. The restarted light made itself leader of the network it remembered, and the border router joined that network as a router or a child. The light took the leader role 14 s after its reset in the first outage and 36 to 38 s after it in the other four, when it had been the leader before; the reason for the difference was not looked into.
- **The start gets a little slower.** `Server Listening` came 3.0 s after the first reset of the run of twenty and 3.7 s after the last. The two restart sets of 2026-12-21 above point the same way. The settings area filling up would explain it; it was not read.
- **One false start.** In a trial before these runs the border router program did not start once (`pair-light.sh` stopped after 30 s, before the light was involved). The cause was not found; the same command worked three minutes later and in the four runs.

Not run: the LP-EM-CC1354P10-6 build, a cold power-up, a restart of the border router's kit, an outage longer than 25 s, an update to another app version, more than one light, antennas or distance, an uplink to a real network, and current draw.

## What had to change in TI's Matter release

| Change | Why |
|---|---|
| `0001`: `-Wno-unused-variable` for `ot-ti`'s radio code | It has unused locals for this chip, and Matter builds with `-Werror` |
| `0002`: no `heap_4.c` for this chip | It clashes with TI's own heap wrapper: duplicate `pvPortMalloc`, undefined `ucHeap` |
| `ot_free(NULL)` does nothing (`apply.py`) | TI's allocator passes NULL to a heap that does not accept it. The joiner's handshake frees a NULL pointer, and the chip stopped there |
| Software SHA-256 (`apply.py`) | With the hardware version selected, every joiner handshake failed (10 of 10 on an earlier build of another TI example app): the device ended each one with a fatal alert. With the software version it joins. The cause in the hardware path was not found |
| EC-JPAKE on, joiner on | TI's Matter settings leave the Thread joiner out |
| OpenThread built from source | The band and the radio are build-time settings, and TI's prebuilt library for this chip did not link |
| Signed image moved from 0x6080 to 0x6000 (`make-flash-hex.py`) | TI's recipe puts it 0x80 above where the bootloader looks, and the kit does not start |
| Bluetooth LE and Thread radio priorities | The values of TI's own SDK table, in place of the Matter platform's |

Upstream: none of these has been reported to TI or sent to the Matter project.

## Licence

The files in `platform/` are Apache-2.0, like the Matter files they change; the text is in `platform/LICENSE`, and `platform/NOTICE` is the Matter SDK's own notice. The three patches carry no licence line of their own and are Apache-2.0 too. `build.sh` and `pair-light.sh` are BSD-3-Clause, as the driver folder. This README, the result rows and the two logs are under CC BY 4.0, as this repository's text is. No TI or Matter source file is copied here; the patches and `apply.py` quote the lines they change. An image you build links TI's prebuilt Bluetooth LE and DMM libraries: read their licence in the SDK before you pass an image on.
