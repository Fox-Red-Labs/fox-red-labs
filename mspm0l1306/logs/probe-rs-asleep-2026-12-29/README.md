# probe-rs on an LP-MSPM0L1306 that is blank or asleep (2026-12-29)

probe-rs built from git (commit ded8603d) reads, resets and writes the chip when its main flash is erased and when it sleeps in STANDBY0. The 0.32.0 release fails all three in both states.

| Chip state | Command | probe-rs 0.32.0 | probe-rs ded8603d | Log |
|---|---|---|---|---|
| STANDBY0 | `read` | 0 of 3 | 3 of 3 | `t1-sleeping.log` |
| STANDBY0 | `reset` | 0 of 3 | 3 of 3 | `t1-sleeping.log` |
| STANDBY0 | `download --verify` | 0 of 3 | 3 of 3 | `t2-sleeping-download.log` |
| main flash erased | `read` | 0 of 3 | 3 of 3 | `t3-blank.log` |
| main flash erased | `reset` | 0 of 3 | 3 of 3 | `t3-blank.log` |
| main flash erased | `download --verify` | 0 of 3 | 3 of 3 | `t3-blank.log` |

More from `t4-extra.log`:

- With `--connect-under-reset`, ded8603d fails 3 of 3 on the sleeping chip. Leave the flag off.
- The attach does not reset the chip: a wake counter kept counting across it, 3 of 3.
- After `download`, the new program starts at the next `probe-rs reset`, 3 of 3 from each state.
- 0.32.0 reads an awake chip 3 of 3, and a blank chip 3 of 3 when the read comes 1 s after a reset pulse. At 15 s it fails 3 of 3.
- The 0.32.0 error is `Target device responded with a FAULT response to the request`.

## How it was run

- Board: LP-MSPM0L1306 with its own XDS110 as a CMSIS-DAP probe (firmware 3.0.0.43), on macOS arm64.
- probe-rs 0.32.0 is the release binary. ded8603d was built with `cargo install --locked --path probe-rs-tools`.
- The sleeping image is `timx_timer_mode_periodic_standby` from MSPM0 SDK 2.11.00.07, built unchanged with TI Arm Clang 5.1.1 at `-O2`. The image written by `download` is `gpio_toggle_output` from the same SDK.
- Each state was entered with a reset pulse followed by a 15 s wait.
- `matrix.py` runs one of the `t*.py` lists and writes the log. The commands are:

```
probe-rs read --chip MSPM0L1306 --protocol swd b32 0x0 4
probe-rs reset --chip MSPM0L1306 --protocol swd
probe-rs download --chip MSPM0L1306 --protocol swd --verify gpio_toggle_output.out
```

## Limits

One board, one host and one probe. Not tested: a real power cycle, STOP mode, Linux or Windows, other probes, other MSPM0 parts.
