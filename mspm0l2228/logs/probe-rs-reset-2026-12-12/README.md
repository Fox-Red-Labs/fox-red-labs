# probe-rs download and reset on the LP-MSPM0L2228, 2026-12-12

probe-rs 0.32.0 writes TI's blink to the LP-MSPM0L2228 and `probe-rs reset` starts it, three rounds out of three with an ELF file and three out of three with an Intel hex file. After `probe-rs download` alone the LED pin is not toggling: the program starts at the next reset. Terms: [docs/vocab.md](../../../docs/vocab.md).

Host: Apple silicon Mac, macOS, probe-rs 0.32.0 from its release archive. Board: LP-MSPM0L2228 Rev. A through its own XDS110 (firmware 3.0.0.43). Image: TI's `gpio_toggle_output` from MSPM0 SDK 2.11.00.07, 496 bytes at 0x0, with no NONMAIN segment (NONMAIN is the chip's configuration flash); the LED is on PB10. The image, SDK and board revision were noted at the time; the logs show the commands and the probe firmware.

```
probe-rs reset    --chip MSPM0L2228 --protocol swd --probe 0451:bef3:<probe serial>
probe-rs download --chip MSPM0L2228 --protocol swd --probe 0451:bef3:<probe serial> --verify gpio_toggle_output.out
probe-rs reset    --chip MSPM0L2228 --protocol swd --probe 0451:bef3:<probe serial>
```

| Series | Files | Result |
|---|---|---|
| ELF: reset, download, reset, reset, then an OpenOCD halt and resume | `run1-*.log` to `run3-*.log` | Every command exit 0, 3 of 3. Download 1.30, 1.25, 1.25 s |
| Intel hex (`--binary-format hex`): the same steps | `hex-run1-*.log` to `hex-run3-*.log` | Every command exit 0, 3 of 3. Download 1.22, 1.31, 1.24 s |
| Is the program running: the GPIOB output register (0x400A3280) read 8 times after each step | `state-run1.log` to `state-run3.log` | After download: the same value in all 8 reads (0 in rounds 1 and 3, 0x400 in round 2), so PB10 is not toggling, 3 of 3. After `probe-rs reset` and after a second one: 0x400 and 0 both seen (PB10 toggling), 3 of 3 |

The debug status register (DHCSR) read 0x01000001 at every point: the core was not halted and not locked up. The times are the whole command on the Mac's clock.

The board was backed up before and restored after, and flash read back equal to the backup; that output is not saved in this folder.

Scripts: `run_series.py` (the two command series) and `run_state.py` (the register reads); both take the probe's serial number from `FRL_PROBE` and write `.txt` files, which are kept here as `.log`. The register reads used the ELF image.

## Not tested

Linux and Windows, a J-Link or other probe, an image that sleeps in a low-power mode, an image with a NONMAIN segment, `probe-rs run`, and a debug session.
