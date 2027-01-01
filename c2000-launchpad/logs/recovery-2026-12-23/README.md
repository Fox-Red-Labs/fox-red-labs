# LAUNCHXL-F2800137 probe: hung, recovered, then left in bootloader mode, 2026-12-23

## Hung probe: recovered by the cable pull

After the requested USB cable pull (not witnessed), at 19:49:

```
OK: probe <probe> is attached to an LAUNCHXL-F2800137 (DEVICEID 0x06FF0500)
```

Main flash (0x20000 words from 0x80000) was then read twice with `tools/c2kbackup.js`. Both reads equal the 2026-12-21 08:54 backup. Nothing was written.

```
151767ad795d0c73db3b232577e33a9ad5ef0bf8014f2c4b9c6fbde32d3243ea  read1
151767ad795d0c73db3b232577e33a9ad5ef0bf8014f2c4b9c6fbde32d3243ea  read2
```

## Bootloader mode: cleared by a cable pull

At 20:03 CCStudio 21.1.0, connecting from a new install, started a probe firmware update that did not finish:

```
FRL-E006 FAILED: CCStudio could not read the board on probe <probe>: fatal: IcePick_C_0: Error: (Error -594 @ 0x0) The firmware updater encountered an error and could not finish. The updater failed to reboot and connect to the XDS110 after downloading the new firmware.
```

The Mac then listed a device named "Tiva Device Firmware Update" (1cbe:00ff, serial 00000000) in place of the probe. Why the update failed is unexplained.

Three `xdsdfu` tries did not bring it back:

| Try | Result |
|---|---|
| `xdsdfu` by the probe's serial | `The requested device was not found on the bus.` |
| Download of `firmware_3.0.0.43.bin` | `Error DFU_ERR_UNSUPPORTED (-5) reported during file download` |
| Download of `firmware_3.0.0.45.bin` | `Downloading image to flash.... Completed.` then `Error DFU_ERR_UNSUPPORTED (-5)` |

The chip's flash was not written.

On 2026-12-31 the USB cable was unplugged and plugged back in. The probe came back by its own name, and `xdsdfu -e` lists firmware 3.0.0.45, so the last download had been written even though `xdsdfu` reported an error. The chip then answered:

```
OK: probe <probe> is attached to an LAUNCHXL-F2800137 (DEVICEID 0x06FF0500)
```
