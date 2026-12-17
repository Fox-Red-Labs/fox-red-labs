# Setting up a third-party LCD on the LP-MSPM0L2228: which SysConfig field does what, and what the registers and frame counter show

At 4-mux the counted LCD frame rate on the LP-MSPM0L2228 is 253.5 per second divided by the SysConfig frequency divider, and the registers read back what the DriverLib calls wrote, for 11 settings, identically in 3 runs. The counted frame-start rate was the same with 1/4 bias and with the charge pump on (127 frames in 2 s in every run). The count says nothing about whether the pump ran or what the glass voltage was: nobody looked at the glass and no voltage was measured, so this page maps fields to registers and frame timing, not to contrast.

Terms: [vocab](../../docs/vocab.md) and the [LP-MSPM0L2228 FAQ](../../mspm0l2228/FAQ.md). **Mux rate** is the number of common (COM) lines the glass shares its segments over; **bias** is the ratio of the voltage steps the module drives the glass with (1/3 or 1/4). **LFCLK** is the low-frequency clock. The **frame-start flag** is the LCD module's status bit that sets once per frame. The **charge pump** raises the supply for the glass. 1 kB = 1,024 bytes. Host: macOS, XDS110 probe, xPack OpenOCD 0.12.0, console 115200 baud. Checked 2026-12-14 with MSPM0 SDK 2.11.00.07, SysConfig 1.28.0 and TI Arm Clang 5.1.1.LTS (`logs/tool-versions.txt`), LFCLK from the board's 32.768 kHz crystal.

## From a glass data sheet to SysConfig

| Glass data sheet says | SysConfig LCD field | DriverLib call | Register bits (read back) |
|---|---|---|---|
| Number of COM lines (static, 2, 3, 4 ... 8) | Mux Rate, plus one COM pin per line | `DL_LCD_setMuxRate` | LCDCTL0 bits 3 and 4 for static to 4-mux (0x05, 0x0d, 0x15, 0x1d in the table below) |
| Frame frequency | Frequency divider | `DL_LCD_setFreqDiv` | LCDCTL0 bits 11 to 15, divider minus 1 |
| Bias (1/3 or 1/4) | Bias Select | `DL_LCD_setBias` | LCDVCTL bit 1 (0 for 1/3, 1 for 1/4) |
| Where the glass supply comes from | Internal Bias Voltage Source (R33 pin or AVDD), Enable Charge Pump, charge pump frequency | `DL_LCD_setBiasVoltageSource`, `DL_LCD_enableChargePump`, `DL_LCD_setVREFInternal` | LCDVCTL bits 3, 5, 6, 7, 8 to 11 |

`mspm0l2228/lcd/lcd_write_memory/` is TI's example with 4 COM lines (PB24 to PB27) and 24 segment lines.

## What the board showed

Each row sets the module with DriverLib, enables it, waits 200 ms, then counts the LCD's frame-start flag for 2 s against SysTick.

| Setting | LCDCTL0 | LCDVCTL | Frames in 2 s | Counted per second | 256 / divider | Counted against that |
|---|---|---|---|---|---|---|
| static, divider 4 | 0x1805 | 0x0c | 127 | 63.5 | n/a | n/a |
| 2-mux, divider 4 | 0x180d | 0x0c | 127 | 63.5 | n/a | n/a |
| 3-mux, divider 4 | 0x1815 | 0x0c | 169 | 84.5 | n/a | n/a |
| 4-mux, divider 1 | 0x001d | 0x0c | 507 | 253.5 | 256 | -1.0 percent |
| 4-mux, divider 2 | 0x081d | 0x0c | 253 | 126.5 | 128 | -1.2 percent |
| 4-mux, divider 4 | 0x181d | 0x0c | 127 | 63.5 | 64 | -0.8 percent |
| 4-mux, divider 8 | 0x381d | 0x0c | 63 | 31.5 | 32 | -1.6 percent |
| 4-mux, divider 16 | 0x781d | 0x0c | 31 | 15.5 | 16 | -3.1 percent |
| 4-mux, 1/4 bias, divider 4 | 0x181d | 0x0e | 127 | 63.5 | n/a | n/a |
| 4-mux, charge pump, 3.02 V reference, divider 4 | 0x181d | 0x7e4 | 127 | 63.5 | n/a | n/a |
| 4-mux, charge pump, 1/4 bias, divider 4 | 0x181d | 0x7e6 | 127 | 63.5 | n/a | n/a |

Source: `logs/run1.txt`, `logs/run2.txt`, `logs/run3.txt` (the 11 lines are identical in all three).

- The counted rate halves each time the divider doubles (253.5, 126.5, 63.5, 31.5, 15.5), so pick the divider from the glass's frame frequency: at 4-mux it is about 253.5 divided by the divider.
- The counted rates sit 0.8 to 3.1 percent under 256 divided by the divider. The larger gaps at divider 8 (1.6 percent) and divider 16 (3.1 percent) are one-frame steps at 63 and 31 frames. The counts are whole frames, so treat each as good to plus or minus one frame in 2 s.
- A suspected cause for the gap: the 2 s window is timed by the chip's 32 MHz oscillator, and if it runs fast the window is short. Not measured.
- Static, 2-mux and 4-mux gave the same counted rate; 3-mux gave 4/3 of it. That the rate does not follow the mux rate for static and 2-mux was not predicted in `EXPECTATION.txt` either way and is not explained here.
- The charge pump rows only show the register bits were set; whether the pump ran was not checked.

## Limits

- No voltage was measured, so which bias or reference setting gives the right contrast on a glass is not shown here. Read the glass data sheet's drive voltage and check it with a meter.
- Nobody looked at the glass; the segments were not checked.
- The example's configuration is 4-mux; no glass was driven or looked at, and no other mux rate was run into one.
- The charge-pump rows set a 3.02 V internal reference; other references were not run.
- Current draw was not measured.

## Build and run

Flashing replaces the program on the board. Back it up first with `python3 tools/frl/frl.py backup --board mspm0l2228 --probe <probe serial>` and restore it from that backup afterwards (restore output: `logs/restore.txt`). Find `<probe serial>` with `xdsdfu -e`.

```bash
bash build.sh
PROBE_SERIAL=<probe serial> bash ../../mspm0l2228/bench/dsflash.sh out/lcd-setup.out
python3 -I host/reset_read.py <probe serial> 32
```

You should see `LCD-SETUP MSPM0L2228 start`, 11 lines starting `CFG`, then `LCD-SETUP DONE`. The image is 2.5 kB of flash and 260 B of RAM (`logs/build.txt`). The run takes about 25 s.

## Source and license

All files here are written by the lab and carry no license header; the repository's code license, BSD-3-Clause, applies (root README, "License"). `board/lcd.syscfg` is derived from TI's `lcd_write_memory` example in `mspm0l2228/lcd/`, and TI's license applies to that example and to the MSPM0 SDK DriverLib, which is used from the install and not copied in. `host/powerloss.py` is a modified copy of the script in `ports/littlefs/host/` (it adds a byte trace and a gap between resets); `host/reset_read.py` uses only its `Ocd` and `drain` helpers. No `third-party/` folder is used.

## Next

Check the glass data sheet's drive voltage and measure it with a meter before trusting any bias or charge pump setting.
