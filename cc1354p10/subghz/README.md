# Sub-1 GHz Thread radio driver for OpenThread on the CC1354P10

A radio platform layer that runs OpenThread on the CC1354P10's Sub-1 GHz radio. It takes the place of `src/radio.c` in TI's [`ot-ti`](https://github.com/TexasInstruments/ot-ti), which drives the 2.4 GHz radio, and builds the same four images: `ot-cli-ftd`, `ot-cli-mtd`, `ot-rcp` and `ot-cli-radio`.

This is not a TI release and not standard Thread. The air interface is IEEE 802.15.4g MR-FSK, 2-GFSK at 500 kbps, on channel page 23: 25 channels at 903 + n MHz. It is not a certified Thread implementation and was not built to become one. It was run only between CC1354P10 kits; no claim is made that it interoperates with any other vendor's Sub-1 GHz device or matches any other specification's PHY.

This repository's `cc1354p10/thread/` covers OpenThread on this chip's 2.4 GHz radio, as `ot-ti` ships it. This folder is the Sub-1 GHz counterpart and does not change that one.

## Files

| File | What it is |
|---|---|
| `ot-ti-subg/radio_subg.c` | The driver. Derived from `ot-ti`'s `src/radio.c`; TI's notice is kept at the top |
| `openthread-core-subg-config.h` | Band, channel masks, default channel, per-channel power caps, CSL settings |
| `ot-ti-subg/openthread-core-subg-wrapper.h` | Project configuration file for the normal build |
| `ot-ti-subg/openthread-core-subgz-wrapper.h` | The same with all 25 channels supported |
| `ot-ti-subg/openthread-core-subg-enforce-wrapper.h` | Test build in which the driver itself refuses channels outside the mask |
| `ot-ti-subg/openthread-subg.syscfg` | `ot-ti`'s SysConfig file with the RF section replaced by the Sub-1 GHz PHY |
| `ot-ti-subg/ot-ti-subg.patch` | Adds an off-by-default `OT_TI_SUBG_DIR` option to `ot-ti`'s CMake files |
| `ot-ti-subg/ot-ti-subg-diag.patch` | Adds a `diag subg` command hook to `ot-ti`'s `src/diag.c`, in every build |
| `ot-ti-subg/ot-ti-2g4-txpower.patch` | Changes `ot-ti`'s 2.4 GHz `radio.c`, in every build that uses it: TX power set or read while the radio is disabled is kept and returned without touching the RF driver. The observation behind it is the `rcp_txpower_before_enable` rows in `data/results/cc1354p10.csv` |
| `ot-ti-subg/ot-ti-subg-dmm.patch` | Bluetooth LE beside Sub-1 GHz Thread: makes the `ot-rcp-ble-controller` build use the SysConfig file below |
| `ot-ti-subg/ot-ti-subg-dmm-board.patch` | Changes that build for the `-1` kit: the board define and the Bluetooth LE controller library follow the board, and `LL_TEST_MODE` is left out |
| `ot-ti-subg/rcp_ble_controller-subg.syscfg` | `ot-ti`'s `rcp_ble_controller.syscfg` with the Thread RF section replaced by the Sub-1 GHz PHY |
| `build-ot-ti.sh` | Applies the patches and builds |
| `docs/build-ot-ti.md` | How the build tools were set up |

`openthread-core-subg-config.h` must stay one folder above `ot-ti-subg/`: the build adds both folders to the include path.

## Build

Needs, on Linux (it was built in Ubuntu under WSL2):

- `ot-ti` at release `thread-v1.4-ti-2.1` with its submodules, in `~/ot-ti` or wherever `OT_TI` points;
- Arm GNU toolchain 12.2.rel1, in `~/opt/arm-gnu-toolchain-12.2.rel1-x86_64-arm-none-eabi` or wherever `GCC_ARMCOMPILER` points;
- SysConfig 1.27.0 in `~/ti/sysconfig_1.27.0`;
- CMake and Ninja on the path (`~/opt/bin` is added to it).

`docs/build-ot-ti.md` has the versions and the traps met while setting these up.

Then:

    bash build-ot-ti.sh --subg LP_EM_CC1354P10_1

The board defaults to `LP_EM_CC1354P10_6` when none is given. Every row under Results used the `-1` kit.

Start from a clean `ot-ti` checkout at the release tag. The script does not check either, has no undo, and a patch that fails to apply stops it with the checkout half-patched (`git checkout .` in `ot-ti` restores the files). The script changes your `ot-ti` checkout: it applies the five patches with `git apply` if they are not there yet, builds into a folder inside it (`build-subg-1` for `--subg` on the -1 kit; `ot-ti`'s own `build` or `build-1` without `--subg`), deletes the raw `.bin` files the build writes (they span the whole address range and are about 1.3 GB each), and with `SUBG_DMM_SPINEL_ON_USB=1` deletes and recreates a `build-subg-dmm-*-src` folder inside the checkout. Hex files go to a `build-ti-cc1354p10-1-subg` folder beside the script.

Without `--subg` the script builds `ot-ti`'s 2.4 GHz images. They are not `ot-ti`'s stock images: all five patches are applied in every mode. `ot-ti-subg.patch` adds the `OT_TI_SUBG_DIR` option, empty by default, and `ot-ti-subg-dmm.patch` acts only when that option is set. Whether the patched 2.4 GHz build still equals `ot-ti`'s own was not checked. The other three change `ot-ti` itself, as the table says.

`--subg-dmm` builds `ot-rcp-ble-controller`: the Sub-1 GHz Thread radio co-processor and a Bluetooth LE controller in one image, sharing the radio through TI's Dynamic Multi-protocol Manager (DMM). That build links TI's prebuilt Bluetooth LE and DMM libraries from your `ot-ti` checkout and the SDK inside it. None of them is in this folder. Read TI's licence for them in the SDK (its manifest names it the TI Text File License) before you pass on an image built this way. The hex files land in a `build-ti-*` folder beside the script; the `.gitignore` here keeps them out of a commit.

### Switches and output

Environment variables the script reads: `OT_TI` and `GCC_ARMCOMPILER` (paths, above); `SUBG_OUT` and `SUBG_BUILD_DIR` (output folder and build tree of a `--subg` build), `SUBG_DMM_OUT` and `SUBG_DMM_BUILD_DIR` (the same for `--subg-dmm`); `SUBGZ_FULL_MASK=1` (all 25 channels supported); `SUBG_ENFORCE_CHANNEL_MASK=1` (the test build described below); `SUBG_DMM_SPINEL_ON_USB=1` (in the `--subg-dmm` build, Spinel on the USB serial port and Bluetooth LE HCI on the header pins instead of the other way round).

The hex files leave out the `.nvs` section, so flashing one keeps the OpenThread settings already on the chip. `OT-TI-COMMIT.txt` in the output folder records the `ot-ti` commit that was built, and `BOARD.txt` the board.

## Results

The numbers are in this repository's results store, `data/results/cc1354p10.csv`, in the rows whose `source` is this file; that store is the reference and there is no second copy here. All are from the author's own two LP-EM-CC1354P10-1 kits. `checked` is `serial` where the bench script read the value from a kit's or the host's console, and `self-report` where only the author's notes remain (the seven rows dated 2026-12-11).

| Test id | Variants used here | What it records |
|---|---|---|
| `stack_support` | `thread-subg-ftd`, `thread-subg-rcp-posix-host`, and five `not_run` rows | the stack formed a network and a second kit used it; the `not_run` rows are the gaps listed below |
| `radio_join` | `thread-subg-ftd-leader`, `-child`, `thread-subg-rcp-posix-host-child` | seconds from `thread start` to leader, or to attached |
| `radio_cmd_success` | `thread-subg-ping-ftd-500b`, `-1000b`, and the same for the other set-ups | ping replies received, in percent, at that payload size |
| `b2b_rtt` | the same without `ping-`, e.g. `thread-subg-ftd-500b` | mean round trip of the replies that arrived |
| `radio_diag_frames_rx` (new) | `subg-500k-100x64b` | frames received of 100 sent with `diag send 100 64` |
| `radio_rssi` | `subg-diag-peer-kit` | RSSI of the last diagnostic frame |
| `rcp_txpower_before_enable` (new) | `2g4-ot-ti-radio-c`, `2g4-with-txpower-patch` | the 2.4 GHz `ot-rcp` answers a TX power get and set sent before the PHY is enabled |
| `ble_scan_reports_5s` (new) | `subg-ble-rcp-earlier-build` | advertising reports from a 5 s passive LE scan on `ot-rcp-ble-controller` |

The three ids marked new are added to `data/benchmark-suite.json` by the same pull request. For the ping and round-trip rows a variant names the set-up, then the payload, then at most one ending: `-first-run` is a single run of 2026-12-12, `-threshold-default` is a control run described below, and `-earlier-build` is a build whose driver source differed from this folder's. Where three runs stand behind a row, `value` is the median and `value_hi` or the note gives the spread.

What the rows say:

- **Full Thread device, this folder's driver:** in three runs on 2026-12-13 the second kit attached and got 20 of 20 pings at 500 bytes (median of the three run means 72 ms) and 10 of 10 at 1000 bytes (133 ms). One run on 2026-12-12 gave the same counts. The builds measured had a `radio_subg.c` that compiles to the same object as this folder's; every edit since was to comments.
- **The clear-channel threshold decides it on these kits.** One of the two kits reads about -74 dBm in an energy scan of its own idle channel, above the driver's default threshold of -80 dBm, so its transmits fail the clear-channel check. The three clean runs had `ccathreshold -60` typed on that kit. A control run straight after, with the threshold back at -80 dBm, got 8 of 20 and 2 of 10, and that kit counted 5256 clear-channel failures. The radio co-processor runs below show the same. Why that kit's floor is raised is not known. Whether the threshold was set in the 2026-12-12 runs is not recorded.
- **Radio co-processor, this folder's driver:** with the image built from this folder's files and the threshold set on the leader kit, the host attached and got 59 of 60 pings at 500 bytes over three runs (20, 19, 20; median of the three run means 228 ms) and 30 of 30 at 1000 bytes (400 ms). The control straight after, threshold back at -80 dBm, got 15 of 20 and 7 of 10. A single run on 2026-12-12 with the threshold not recorded had lost pings the same way (11 of 20, 3 of 10; the `-first-run` rows), and an earlier build that day had all of them.
- **2.4 GHz `ot-rcp` with `ot-ti`'s own `src/radio.c`** (whether this folder's other patches were applied in that build is not recorded)**:** a TX power get or set sent before the PHY was enabled got no reply, and the radio co-processor stayed unresponsive until reset (2 runs). With `ot-ti-2g4-txpower.patch` it answered. The cause is not established.
- **Bluetooth LE beside Sub-1 GHz Thread, an earlier build:** an LE scan ran with Thread idle, and Thread pinged with Bluetooth LE idle. Both active at once was not run in this folder's `--subg` and `--subg-dmm` build modes. In an experimental combined image of the author's, not in this folder (the full Thread device on this driver plus TI's Bluetooth LE peripheral under TI's DMM scheduler), each radio worked with the other idle, but with Bluetooth LE advertising or connected and the Sub-1 GHz receiver on, the radio stalled within seconds. The cause is not established and it is not shown to be in this driver. Treat Bluetooth LE and Sub-1 GHz Thread at the same time as not working.

On TX power: the runs used the default setting, 10 dBm requested, on channel 12, which this driver's table caps at 5 dBm outside diagnostic mode. The applied power was not logged; the diagnostic row is exempt from the cap.

Not recorded, so not in the rows: tool versions beyond those in `docs/build-ot-ti.md`, the source of the builds marked earlier, and the spacing between the kits. The posix `ot-cli` host was built from an `ot-br-posix` checkout with local changes and a project configuration file of the author's, so it is not a clean upstream build; its exact state is not published here.

### Method

Two kits on one bench, each on its own XDS110 probe, no external antennas fitted (the antenna connectors were left empty), so the rows show function and not range. The first kit formed a network (`dataset init new`, channel 12, `ifconfig up`, `thread start`) and the second joined it with the same dataset; then `ping <leader mesh-local address> <size> <count> 1` from the second kit. The state was polled every 0.5 s, so the leader and attach times are upper bounds. `counters mac` was read after each run. The diagnostic count used `diag send 100 64` on one kit and `diag stats` on the other. For the radio co-processor rows the second kit ran `ot-rcp` and the same commands were typed into the host's `ot-cli`. The TX-power-before-enable check sent Spinel frames (a get and a set of the PHY TX power property before the PHY enable property) to a 2.4 GHz `ot-rcp` fresh from a probe reset, and the LE scan sent HCI commands (reset, set scan parameters, scan enable for 5 s) to an `ot-rcp-ble-controller` built without `SUBG_DMM_SPINEL_ON_USB`, where HCI is on the kit's USB serial port, at 921600 baud (the ping rows of that image family used a second build with `SUBG_DMM_SPINEL_ON_USB=1`, where Spinel is on USB instead); both used small scripts of the author's that are not in this folder.

Not run on hardware, each with a `not_run` row: `ot-cli-mtd`; any image on the default board `LP_EM_CC1354P10_6`; CSL and timed transmit and receive (the timing constants marked `ESTIMATE` in the driver are estimates); Bluetooth LE and Thread active at once; and the build with `SUBG_ENFORCE_CHANNEL_MASK`.

Upstream: the five patches change `ot-ti`. They have not been sent to that project.

Known limitations:

- The default clear-channel threshold is -80 dBm. A kit whose own receiver reads more than that on an idle channel fails its clear-channel checks and loses traffic while still attaching; raise the threshold on that kit (`ccathreshold -60` on the command line, or the host's equivalent for a radio co-processor). It does not survive a reset. See the control run under Results.
- `SUBG_ENFORCE_CHANNEL_MASK` is off. An earlier form hung the radio co-processor when a host worked on a refused channel (the `thread-subg-enforce-mask` row is `not_run`). An error return where OpenThread's SubMac asserts success was removed as the likely cause; the current form has not been run on hardware.
- The default board, `LP_EM_CC1354P10_6`, was built but not run.
- Received frames with a 4-byte FCS were not checked. The receive sensitivity value is an estimate, and the per-channel power caps are first values.
- `otPlatRadioSleep` returns busy while a transmit is in progress.
- The driver logs through a platform log function when the image has one (a weak symbol; the comment in `radio_subg.c` names the file it expects). No Matter build is in this folder.
- Diagnostic mode (`diag subg`, test carrier and test frames) is exempt from the channel mask and the per-channel power caps.
- The channel plan and power caps are for 902 to 928 MHz. No other region's limits are implemented, and nothing here is a statement that a product built from it meets any radio rule.

## Licence

BSD-3-Clause. `radio_subg.c` and `openthread-subg.syscfg` are derived from files in `ot-ti` and keep TI's copyright notices; `rcp_ble_controller-subg.syscfg` likewise; the patches change files of `ot-ti`, which its `LICENSE` file puts under BSD-3-Clause. This README, the text in `docs/` and the result rows are under CC BY 4.0, as this repository's text is.

By rupolom. Built with AI assistance (Claude Fable 5.2 from Anthropic); noted for anyone who builds on this later.
