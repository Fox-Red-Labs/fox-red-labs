<!-- experiment
id: E340
board: LP-MSPM0G3519
date: 2026-11-13
status: works
reached: verified
line: Two more driver faults (single-transfer mode for memory-to-memory, destination width shifted twice) kept every copy of more than one byte from completing; with patch 0012 the 13-case test, loop_transfer and chan_blen_transfer all pass on the G3519 and the L2228.
-->
# Why does Zephyr DMA on the MSPM0 say "this platform do not support the dma channel", "ERROR: unfinished transfer" or "ERROR: transfer timeout", and does the fix hold on more than one board?

**Short answer.** The driver never set up the context that `dma_request_channel()` reads, so every request failed with "this platform do not support the dma channel" (first seen in [the earlier Zephyr samples run](2026-11-12-zephyr-drivers-mspm0-mspm33.md)). Patch 0011 fixes that together with a size-unit error, and it holds: the channel is granted on the G3519 and the L2228. The copy itself then failed for two more reasons, found from the channel registers after a failed copy: memory-to-memory ran in single-transfer mode, which moves one element per trigger, and the destination width was shifted twice so it stayed at one byte. Patch 0012 fixes both. With it, on both boards, `dma_mspm0` passes 13 of 13 (was 6), `loop_transfer` 2 of 2 with 1 skip (was 0) and `chan_blen_transfer` 4 of 4 (was 0).

Quick lookup, by message:
- [G3519: "this platform do not support the dma channel" or "ERROR: unfinished transfer"](../../mspm0g3519/FAQ.md#zephyr-says-this-platform-do-not-support-the-dma-channel-or-error-unfinished-transfer-on-the-lp-mspm0g3519-what-now). Both strings were seen on the G3519 only.
- [L2228: "ERROR: transfer timeout (dma_callback not called)"](../../mspm0l2228/FAQ.md#zephyr-says-error-transfer-timeout-dma_callback-not-called-on-the-lp-mspm0l2228-what-now), the string its failing copies print.
- Only 6 of 13 pass: [G3519](../../mspm0g3519/FAQ.md#zephyrs-dma-test-passes-only-6-of-13-on-the-lp-mspm0g3519-what-now), [L2228](../../mspm0l2228/FAQ.md#zephyrs-dma-test-passes-only-6-of-13-on-the-lp-mspm0l2228-what-now).
- [`rtc_api` "Invalid tm_year" on the L2228](../../mspm0l2228/FAQ.md#rtc_api-says-invalid-tm_year-on-the-lp-mspm0l2228-what-now), unresolved.

Terms: DMACTL is channel 0's control register; SA and DA are its source and destination address registers; DMASZ is its transfer-count register; DCO is the Developer Certificate of Origin sign-off line on a commit; twister is Zephyr's test runner; an MCUboot slot is the flash region Zephyr's bootloader (MCUboot) reserves for the application image. More in [vocab](../vocab.md).

Setup: Zephyr `main` `f8da8ea37` plus the open I2C and flash pull requests, GCC 12.2 (`cross-compile`), twister `--build-only --force-toolchain`, Patches: `portability/zephyr-drivers/patches/0011-*.patch` and `0012-*.patch`; test: `portability/zephyr-drivers/tests/dma_mspm0/`.

## 1. Question

Zephyr main has an MSPM0 DMA driver and a stock `loop_transfer` test, and the test failed on the first transfer in [the earlier samples run](2026-11-12-zephyr-drivers-mspm0-mspm33.md). Is the driver wrong, the test setup wrong, or the chip?

## 2. What was found

| Finding | Fixed by | Evidence |
|---|---|---|
| `struct dma_context` was the first member of the driver data but its `magic`, `dma_channels` and `atomic` fields were never set, so `dma_request_channel()` returned -EINVAL for every call | 0011 | `include/zephyr/drivers/dma.h` reads them from `dev->data`; the driver's init wrote none of them |
| The size register counts transfers, the driver wrote the byte count | 0011 | Only equal for byte width; wrong for half-word and word transfers |
| Memory-to-memory was never started: the channel was enabled but the software request bit was not set | 0011 | `DL_DMA_startTransfer` was not called; the test saw "ERROR: unfinished transfer" |
| Memory-to-memory ran in single-transfer mode, so only one element moved per trigger and copies of more than one byte still failed with "ERROR: unfinished transfer" | 0012 | section 5 |
| The destination width was shifted twice and stayed at one byte | 0012 | section 5 |
| `reload` refused memory-to-memory | 0011 | switch had no case |
| Boards chose the MCUboot slot (0x8000) as code partition, so stock tests link where no bootloader sits | 0011 | The same trap as in [the earlier samples run](2026-11-12-zephyr-drivers-mspm0-mspm33.md) (flash partitions); the choice is dropped on all three boards |
| DMA, RTC were off or missing from the board `supported:` list, so twister filtered the stock `loop_transfer` and `rtc_api` tests (164 of 177 driver test scenarios filtered on the G3519) | 0011 | Count read from the twister run; the log was not saved |

## 3. What was built

Patch 0011 (one Zephyr commit, DCO line is a placeholder): the driver fix, RTC on and aliased, `dma` and `rtc` in the supported lists, and `tst_dma0` overlays for `loop_transfer`. After it twister builds on the G3519: `loop_transfer`, `rtc_api`, `rtc_api_helpers`, `rtc_utils`, `rtc shell`; on the L2228: `chan_blen_transfer` and the RTC suites (`loop_transfer` does not fit its 32 kB RAM). The new test `drivers.dma.mspm0` has 13 cases written as: normal (byte, half-word, word, 100 repeats), boundaries (1 byte, one word, zero length refused, size not a multiple of the width refused, the 65535-transfer register limit), faults (channel out of range, width mismatch, all channels busy then freed, stop mid transfer leaves the channel usable). Concurrency and soak are not covered. It builds for the three boards from one source.

## 4. Run on silicon, 2026-11-13

After a USB replug both probes attached. Zephyr branch `frl/zephyr-gap-2026-11-13` commit `2084046e2` (build `2084046e2366`), twister build, flashed with DSLite after an nRST pulse, console read at 115200. Each board was backed up first and restored afterwards with read-back equal (G3519 to its 2026-11-12 backup, sha256 `9aedd9ab65e298af`; L2228 to its backup from this run, `f30eaae0bec4ab13`). Logs: `portability/zephyr-drivers/logs/`; rows: `data/results/mspm0g3519.csv`, `mspm0l2228.csv` (`zephyr_support`).

| Test | Board | Result |
|---|---|---|
| `dma_mspm0` (13 cases) | G3519 | 6 pass, 7 fail |
| `dma_mspm0` | L2228 | 6 pass, 7 fail (same cases) |
| stock `dma/loop_transfer` | G3519 | 0 pass, 2 fail, 1 skip: "unfinished transfer" |
| stock `dma/chan_blen_transfer` | L2228 | 0 pass, 4 fail: "ERROR: transfer timeout (dma_callback not called)" |
| stock `rtc/rtc_api` | L2228 | 2 pass, 1 fail: "Invalid tm_year", the year read back after `rtc_set_time` is out of range; cause not found |
| stock `spi/spi_loopback`, internal loopback | L2228 | 48 pass, 0 fail, 8 skip (two configurations) |
| stock `spi/spi_loopback`, wired | L2228 | not run: needs a MOSI to MISO wire |

The six passing `dma_mspm0` cases are the ones that stop at configuration (zero length refused, size not a multiple of the width refused, count limit, channel out of range, width mismatch, one byte). Every case that copies more than one byte fails: the 1 KiB byte copy times out after 500 ms, the half-word, word and one-word copies and the 100 repeats fail fast. Not traced further here.

Not run: `loop_transfer` on the L2228 (does not fit 32 kB RAM), the G3507, the counter, hwinfo, watchdog, entropy, CAN and DAC suites, the mutation check, concurrency, soak and peripheral-to-memory transfers.

## 5. Why copies of more than one byte failed, 2026-11-13

A small diagnostic image (one copy each of 16 bytes, 4 bytes as one word, 8 bytes as half-words and 16 bytes as words, then a print of channel 0's registers, base `0x4042A000`) ran with the 0011 driver on both boards. Both boards read the same values. Logs: `portability/zephyr-drivers/logs/<board>-dma-diag-before.txt`.

| Copy | DMACTL after config | After 100 ms | Bytes right |
|---|---|---|---|
| 16 bytes, byte width | `0x00330000` | DMACTL `0x00330002`, SA and DA up by 1, DMASZ 15, no callback | 1 of 16 |
| 4 bytes, word width | `0x00330200` | DMASZ 0, callback came, SA up by 4, DA up by 1 | 1 of 4 |

Reading the two values:

- DMACTL bits 29:28 are 0, single-transfer mode: each trigger moves one element. The one software request moved one element; the channel stayed enabled (bit 1) waiting for a trigger that never comes. TI's `dma_block_transfer` DriverLib example for the G3519 uses `DL_DMA_SINGLE_BLOCK_TRANSFER_MODE` for the same copy.
- The destination width field (bits 13:12) is 0, byte. `DL_DMA_configTransfer()` shifts `destWidth` left by 4 itself, and the driver passed `DMA_DMACTL_DMADSTWDTH_*`, which is already shifted. The width bits landed in the source increment field (bits 19:16, where they did no harm next to the increment value) and the destination wrote one byte per word read.
- The six cases that passed before stop at configuration, or copy one byte, the only copy that works in single mode. The cases that failed fast after a timeout found their channel still marked busy: the test releases a channel without `dma_stop()`, and the driver had no `chan_release`.

An OpenOCD read of the same registers (`mdw 0x4042b200 4`) gave `00330002 2000025d 2000021d 0000000f`, the stuck single-mode state; OpenOCD's `init` restarts the image, so that read is from the restarted image's first copy.

Patch 0012 (Zephyr commit `66e4bceef` on the same branch): block mode for memory-to-memory (peripheral transfers keep single mode), `DL_DMA_WIDTH_*` values for both widths, the channel interrupt flag cleared before it is enabled, `pending_length` in bytes as the DMA API defines it, and a `chan_release` that stops the channel.

| Test | Board | Before (0011) | After (0012) |
|---|---|---|---|
| `dma_mspm0`, 13 cases | G3519 | 6 pass, 7 fail | 13 pass |
| `dma_mspm0` | L2228 | 6 pass, 7 fail | 13 pass |
| stock `loop_transfer` | G3519 | 0 pass, 2 fail, 1 skip | 2 pass, 1 skip (suspend not supported) |
| stock `loop_transfer`, `CONFIG_DMA_LOOP_TRANSFER_SIZE=2048` | L2228 | not run (8 kB default does not fit 32 kB RAM) | 2 pass, 1 skip |
| stock `chan_blen_transfer` | G3519 | not run | 4 pass |
| stock `chan_blen_transfer` | L2228 | 0 pass, 4 fail | 4 pass |
| diagnostic image, 4 copies | both | 0 of 4 right | 4 of 4 right |

Built with `west build` (not twister) from a checkout with the fix in the working tree, the same source that was then committed as `66e4bceef`, so the boot line still names `2084046e2366`; `loop_transfer` and `chan_blen_transfer` used a `tst_dma0` overlay where the board had none. Each board was backed up first and restored afterwards with read-back equal (G3519 `9aedd9ab65e298af`, L2228 `f30eaae0bec4ab13`). Logs: `portability/zephyr-drivers/logs/*-fixed2.txt`.

## 6. Next moves

Run the same three tests on the G3507 (not run so far). Peripheral-to-memory and memory-to-peripheral transfers are untested (single mode is kept for them). Then the RTC year read-back on the L2228, UART async on the DMA driver, and `pm_device` actions (Zephyr's power-management hooks).

## 7. Limits

One run per test per board; memory-to-memory only, no peripheral transfers, no concurrency or soak; the G3507 not run; the L2228 `rtc_api` year failure is unresolved. The DCO identity in the commit is a placeholder and no upstream pull request was opened (TI's contribution policy is checked first).
