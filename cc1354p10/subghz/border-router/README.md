# A Linux Thread border router with a CC1354P10 as its S1G radio

OpenThread's border router (`ot-br-posix`) on a Linux computer, with a CC1354P10 kit as its radio on the S1G (sub-1 GHz) band of [`cc1354p10/subghz/`](../README.md). The kit runs that folder's `ot-rcp` image and is connected by its USB serial port.

```text
 Linux: otbr-agent --USB serial, Spinel-- [ kit: ot-rcp ] ~~ S1G Thread ~~ [ other kits ]
```

The stock `ot-br-posix` does not work on this band as it is: it takes channels 11 to 26 only, whatever the radio says. This folder has the settings that fix that, a build script at a pinned commit, and a check that runs with or without a kit.

By rupolom. Built with AI assistance (Claude from Anthropic); noted for anyone who builds on this later.

This is not standard Thread and not a certified border router; see the driver folder's README for the radio setting.

## Known limitations

- **No uplink was tried.** The check gives the border router a dummy network interface inside a private namespace. Reaching the Thread devices from a home network, or the internet from them, was not tried.
- IPv6 only: NAT64 is off. So are D-Bus, the web page, the REST server, TREL and power calibration.
- 2.4 GHz devices cannot join this network, and one radio serves one band.
- `ot-br-posix` and the kit's `ot-rcp` are built from different OpenThread commits (`c48b28891cc2` and `c9c19aa9f`).
- No external antennas were fitted; the results show function, not range.

## Files

| File | What it is |
|---|---|
| `build-otbr.sh` | Builds `otbr-agent` and `ot-ctl`, and a simulated radio for the check |
| `check-otbr.sh` | Checks the build: channels, forming a network, the service registry, and optionally a second device joining and answering pings |
| `openthread-core-otbr-subg-config.h` | The OpenThread settings. The band itself comes from `openthread-core-subg-config.h` in the folder above, which the kit's image is built with too |
| `RESULTS-ROWS.csv` | The measured rows, in the lab's results columns. The test name `otbr_joiner_s` is this folder's own; it is not in `data/benchmark-suite.json` |
| `check-log-2026-12-21.txt` | The output of the eight runs behind the rows |

## Build

For Linux or WSL, no root. Clone this repository inside Linux or WSL. Needs git, CMake 3.13 or later, Ninja, a C++17 compiler and Python 3; the check also needs `unshare` (util-linux) and `ip` (iproute2).

    ./build-otbr.sh

It clones `ot-br-posix` from GitHub at commit `83f43f296a8b` into `~/ot-br-posix-subg` (or uses the checkout `OTBR_DIR` names, if it is at that commit) and writes the programs to `out/`. It changes one file in that checkout, OpenThread's simulated radio, so that the simulation takes this band's channels; `otbr-agent` does not use that file. If the first clone is interrupted, delete that folder and start again: the script does not notice missing submodules.

The tested programs were built by this script with GCC 9.4, CMake 3.28.6 and Ninja 1.12.1, from a copy of a checkout the author already had, named with `OTBR_DIR`. The clone step was run from nothing against local copies of the six repositories, with no network, and gave the same files; it has not been run against GitHub.

## Check

Without a kit:

    ./check-otbr.sh

With a kit running `ot-rcp` (`bash ../build-ot-ti.sh --subg LP_EM_CC1354P10_1`):

    ./check-otbr.sh --radio /dev/ttyACM0

With a second kit running the driver folder's `ot-cli-ftd`, which joins by code and answers pings of 64, 500 and 1000 bytes:

    ./check-otbr.sh --radio /dev/ttyACM0 --joiner <code>

The code is yours to choose: 6 to 32 digits and capital letters, no I, O, Q or Z. When the script says it is waiting, type on the second kit `factoryreset`, `ifconfig up`, `joiner start <code>`, and after `Join success`, `thread start`. The kit gets the network's keys over the air; nobody types them.

Add `--cca -60` for kits on one bench, and type `ccathreshold -60` on the second kit before `ifconfig up`. At the driver's default of -80 dBm the author's two kits lost pings and had longer round trips (see the known limitations of the driver folder).

A joined full device turns from child to router at some moment in its first minutes. A ping can be lost while the border router looks up its new place; the script then says so and runs that set once more.

A ping set passes only when all 20 replies arrive, so at the default threshold the check can end with FAIL lines and exit status 1 on a build that works: two of the author's three runs did.

The script runs in private namespaces, so it needs no root, does not touch the computer's own network, and the network it forms is gone when it ends. That was tried on Ubuntu 20.04.2 under WSL2 (kernel 6.18) only. A system that restricts user namespaces for ordinary users will stop it at the start; newer Ubuntu releases are reported to do so through AppArmor, which was not tried.

## Run it for real

Not tried by the author. The check starts the program like this, with a dummy interface in place of the real one:

    otbr-agent -I wpan0 -B <network interface> 'spinel+hdlc+uart:///dev/ttyACM0?uart-baudrate=921600'

Outside the namespaces that needs root. The computer must also forward IPv6 and accept router advertisements on that interface; `ot-br-posix` has scripts that set this up, and [OpenThread's border router guide](https://openthread.io/guides/border-router/prepare) describes it.

## What the settings do

| Setting | Why |
|---|---|
| Posix configuration file off | With it on, `ot-br-posix` takes its channel mask from an example file (channels 11 to 26). It accepted channel 26 and refused channel 0. (Seen on the simulated radio of an earlier build, which reported all of channels 0 to 24. The driver folder's mask now leaves out 5, 8, 9, 10, 13, 16, 17 and 18.) |
| Power calibration off | It needs that file |
| CSL receiver off | OpenThread's posix platform does not implement it, and a border router does not use it |

Upstream: nothing here has been sent to OpenThread. No change to `otbr-agent` itself was needed.

## Results

Measured on 2026-12-21 by the author on two LP-EM-CC1354P10-1 kits a few centimetres apart, without antennas; not repeated on the lab's bench. Kit 1 ran `ot-rcp`, kit 2 `ot-cli-ftd`, both built on 2026-12-19 from the driver sources now in this repository (sha256 of the hex files starts `f9a6ce65a2b3` and `ca3c8829d0eb`; the driver compiled again from the published file with the same command gives the same object as in that build, debug information aside), and `otbr-agent` ran in Ubuntu under WSL2. Eight runs of `check-otbr.sh --radio ... --joiner ...`, both kits reset before each. The rows are in `RESULTS-ROWS.csv`; the script's output is in `check-log-2026-12-21.txt`. (Its `radio:` line shows the version text built into `ot-ti`, which release `thread-v1.4-ti-2.1` still gives as `ti-1.0-ea-1.0`.)

| | `--cca -60`, both kits, 5 runs | Default threshold (-80 dBm), 3 runs |
|---|---|---|
| Channel, network and service checks | 11 of 11 in every run | 11 of 11 in every run |
| Network formed after | 7 to 8 s | 7 s |
| Second kit joined by code | 5 of 5, in 15.6 to 15.7 s | 3 of 3, in 15.9 to 16.5 s |
| Pings of 64 bytes | 100 of 100, 45 ms | 60 of 60, 108 ms |
| Pings of 500 bytes | 100 of 100, 223 ms | 59 of 60, 611 ms |
| Pings of 1000 bytes | 100 of 100, 400 ms | 57 of 60, 2030 ms |

The join time is the second kit's own, from `joiner start` to `Join success`. The round trips are the median of the run averages. In two runs the second kit turned from child to router during a ping set, which then lost replies (19 of 20 at -60 dBm, 17 of 20 at the default); the script said so and ran the set again, and the table counts the second set.

Earlier the same day the same programs ran 13 more times with an earlier version of the check script. All 13 formed a network, and in the 9 that had a second kit it joined, once only at the second try (24.3 s; default threshold). Their pings are left out, because that version pinged an address that changes with the kit's role.

Not run: an uplink to a real network, more than one device, antennas or distance, a run longer than a few minutes.

## Licence

The code is BSD-3-Clause, as the driver folder. This README, the result rows and the log are under CC BY 4.0, as this repository's text is. No OpenThread source file is copied here.
