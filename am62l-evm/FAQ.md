# TI TMDS62LEVM (AM62L EVM) from a Mac: errors, causes and fixes

Problems hit bringing up the TMDS62LEVM (AM62L32: two Cortex-A53, 160 kB on-chip SRAM, 2 GB LPDDR4) from a Mac on 2026-10-21 and 2026-10-22. Each answer starts with the fix and quotes the error text. Versions: Apple M4 Mac, CCStudio 21.0.1 (DSLite 21.0.0.4166), XDS110 firmware 3.0.0.32, TI Linux SDK 12.01.00.05.03, Zephyr commit a915b2f. 1 kB = 1,024 bytes.

Cause tags: Setup or handling (how it was plugged in or set); Tool or docs (a tool or missing instruction); Third-party behavior (macOS, Zephyr, TF-A, Linux); Chip limit; Unknown.

## Console and serial

### The serial port is silent, or prints junk, though the board is powered. What now?

Read with a program that sets the rate and keeps the port open: `python3 -I am62l-evm/tools/capture.py /dev/cu.usbserial-<id>0 115200 console.log`. `stty -f PORT 115200` followed by `cat PORT` reads at 9600 on macOS, because the setting reverts when `stty` closes the device. Source: `am62l-evm/tools/capture.py`.

### The console stays silent with the switches as shipped. Is the board dead?

No SD card is in the slot, so the boot ROM waits silently on the shipped SD-primary setting. Insert a bootable card, or set UART boot (SW3.4 ON, SW3.3 ON, SW3.2 ON, SW3.1 OFF) and power cycle.

### I changed SW3 and nothing changed. Why?

Unplug and replug J17. The SW7 warm reset does not re-read the boot switches.

### UART boot never shows the ROM's `C`. Which switches?

Set SW3.4 ON, SW3.3 ON, SW3.2 ON, SW3.1 OFF. The user guide lists SW3.4 first, so a row read left to right gives the reverse. Watch FT4232 port A (suffix 0) at 115200; a lone `C` appears about once a second. Source: `docs/experiments/2026-10-22-am62l-linux-zephyr-amp.md`.

### The Mac lists the XDS110 but no `/dev/cu.usbserial-*` port, so the console is silent.

The console is the FT4232HL on J7, a separate micro-USB cable from the debug probe on J8. If `ioreg -p IOUSB` shows the XDS110 and no FTDI device, J7 is unplugged or unpowered: plug a micro-USB cable from J7 into the Mac or the hub, then four `usbserial` ports appear and the third one is the Linux console at 115200 (2026-11-08).

## Debug probe and DSLite

### DSLite says "An invalid processor ID has been found". What is wrong?

The connection file lists only the `tixds510cs_dap` driver. Add `cortexA53`, `cortexM`, `etbcs`, `csstm` and `ctset2`; `am62l-evm/tools/AM62L_TMDS62LEVM.ccxml.template` has them. The board is not at fault.

### Does a DSLite connect change the DDR or the PLL?

With CCStudio's stock `AM62L_SK_EVM` board file, yes: its A53 GEL runs `Set_MAIN_PLL0_HSDIV2_CLKOUT_400MHz`, `PD_DDR_PowerUp` and `DDR_Init` on connect. Use `am62l-evm/tools/AM62L_TMDS62LEVM_nogel_board.xml` (empty GEL), which `load_sram.sh` sets up.

### DSLite prints a firmware warning about the XDS110. Do I update it?

The warning says DSLite wants 3.0.0.43 and the probe has 3.0.0.32. Connect, halt and load work with 3.0.0.32; no update was needed. Source: `docs/experiments/2026-10-21-am62l-sram-zephyr.md`.

### DSLite cannot connect to core 1: error -1062. How do I start core 1?

The core is powered down. Start it with a PSCI call from U-Boot: `python3 am62l-evm/tools/psci_stub.py cpu_on 0x1 <entry>`, paste the printed lines at `=>`; `rc = 0x0` means started. Source: `docs/experiments/2026-10-22-am62l-linux-zephyr-amp.md`.

## Boot and storage

### U-Boot prints "Transfer data timeout" or "Card did not respond to voltage select! : -110". Is the board broken?

The micro-SD card is bad or unseated; the eMMC answered on the same board. Boot over UART and use a USB stick for Linux. The card on hand was the suspect; no second card was tried. Source: `docs/experiments/2026-10-22-am62l-linux-zephyr-amp.md`.

### U-Boot hangs on `usb start`. What now?

Power cycle with the stick already plugged in. `usb start` after hot-plugging a stick into a running board hung U-Boot.

### The boot ROM takes a 54-block image from `mkphase1.sh` and then pings `C` again.

It refused the image (four certificate variants tried, SoC is HS-FS). It returns to its ping within 3 s. After a transfer cut off part-way it was silent about 4 minutes before pinging. Not resolved. Source: `docs/experiments/2026-10-24-am62l-linux-zephyr-link.md`.

### The AM62L stops after `BL1` and `ENTERING WFI` when booting from the micro-SD card. What now?

Check three things, then power cycle with J17 out for 30 s: SW4 = ON ON OFF OFF OFF OFF ON OFF (not the no-boot setting used for JTAG), SW2 = OFF ON OFF OFF, SW3 all OFF, and the card pushed fully into the slot. With the card half in, U-Boot prints `MMC: no card present` while the boot ROM still read the card for the first stage, so the console shows `C`, BL1 notices and then silence, repeating. After seating the card, `mmc rescan` then `boot` at the `=>` prompt reached the login. Source: `docs/experiments/2026-10-24-am62l-sd-boot-stall.md`.

### I wrote the SDK image to the SD card from Linux and the checksum of the whole card differs from the source.

udev mounts both partitions read-write when the write ends, which changes the ext4 superblock (1 MiB at the start of partition 2). Unmount `/run/media/*mmcblk1*` before the read-back, or compare by chunks and expect one differing megabyte. Source: `docs/experiments/2026-10-24-am62l-sd-card-and-ps5-driver.md`.

### Can I use `kexec` to try a test kernel on the TMDS62LEVM?

No. `kexec` starts a new kernel from the running Linux without the boot loader; load the test kernel from U-Boot into RAM instead (not yet run here with a Linux test kernel), and end the run with `reboot -f`. On 2026-12-31 a kernel started with `kexec -e` booted once, then a `kexec` back into the card's 6.18.38 kernel panicked in early boot (undefined instruction from `its_init`) and the console went silent. A DSLite system reset and a reset-line toggle brought nothing back; it needed a power cycle by hand. The test kernel had printed `GICv3: CPU0: Booted with LPIs enabled, memory probably corrupted`; that this caused the panic is suspected, not shown. This was one run. `systemctl kexec` failed at the kexec step and did a normal reboot (`docs/research/forum-queue/evidence/2026-12-31-am62l-upstream/how.md`).

## Zephyr drivers

### The first I2C read after a Zephyr reboot returns `-116`. What now?

Set `CONFIG_I2C_BUS_RECOVERY=y` and do the read again: the second read recovers the bus. The EEPROM on `main_i2c0` was cut off in the middle of a read and holds the data line low, and a warm reset does not clear it. Zephyr main (69b0171c0427) does not look at the bus before the first transfer after boot, so that one waits 1 s and fails. Without bus recovery, boot Linux once. Source: `docs/experiments/2026-12-22-am62l-zephyr-i2c-stuck-bus.md`.

### `wdt_disable()` resets the board at once. Why?

Do not call it on this chip. Zephyr's `wdt_ti_rti` driver writes 0 to the watchdog's key register, and any value other than the two feed keys causes a reset, even if the watchdog was never started (3 of 3, Zephyr pull request 127237 at 85a823dda144, 2026-12-31). Once started, the watchdog runs until the next reset: feed it with `wdt_feed()`, or do not call `wdt_setup()`. `tests/drivers/watchdog/wdt_basic_api` calls `wdt_disable()`, so from its second start it resets at `test_wdt_callback_1` every time.

## Zephyr on core 1

### Zephyr in on-chip SRAM beside Linux fails or breaks Linux. Why?

Linux owns 0x70800000 to 0x7080FFFF (the SCMI mailbox is at its start). WKUP SRAM at 0x707F0000 holds 34 kB of live TF-A code. Reads of MAIN SRAM above 0x70810000 give a bus error from the normal world. Link Zephyr in DDR at 0xE0000000 and boot Linux with `mem=1536M`. Source: `docs/experiments/2026-10-22-am62l-linux-zephyr-amp.md`.

### Zephyr started by PSCI runs at which exception level?

Non-secure EL1. TF-A on this build starts a secondary core there, so build the image for non-secure EL1 with no EL3 code. Source: `docs/experiments/2026-10-22-am62l-linux-zephyr-amp.md`.

### `/dev/mem` will not show Zephyr's ring from Linux.

Boot Linux with `mem=1536M`: the ring at 0xEFFFF000 then lies outside Linux's memory and `/dev/mem` allows the read. `cpuidle.off=1` was set in the run that worked; it was not tested without. Source: `docs/experiments/2026-10-22-am62l-linux-zephyr-amp.md`.

### The 144 kB Zephyr SRAM image panics at start-up. The 80 kB image will not link.

Give the 144 kB image 8 translation tables (`bare-el3.conf`); 6 panicked in the simulator. The 80 kB MAIN-SRAM map is 24 kB short even with every cut; the floor for hello world is 104 kB. Source: `am62l-evm/zephyr/README.md`.

### The Zephyr build fails in Kconfig with a path error.

The workspace path has a space. Move it to a path without one; a symlink does not help because `west` resolves the real path. Source: `am62l-evm/zephyr/README.md`.

### Zephyr on core 1 stops Linux's interrupts.

Build Zephyr with `patches/gic-skip-distributor.patch` (`CONFIG_GIC_SKIP_DISTRIBUTOR`) so it leaves the GIC distributor alone. Source: `am62l-evm/zephyr/README.md`.

### There is no `west flash` for this board. How do I load an image?

Load from U-Boot (`fatload`, then `go 0x82000000` for `build-ddr`) or over JTAG with `load_sram.sh`; Zephyr's docs say OpenOCD needs a build newer than 0.12.0. Source: `am62l-evm/zephyr/README.md`.

### I send an SGI from Linux to core 1 and Zephyr never takes it.

Use SGI 0 to 7. Writes that enable SGI 8 to 15 in core 1's redistributor (`GICR_ISENABLER0`) are ignored from the non-secure world on this chip. Source: `docs/experiments/2026-10-24-am62l-linux-zephyr-link.md`.

### After a first run, Zephyr on core 1 starts but gets no doorbell.

If the last run ended with PSCI CPU_OFF inside the SGI handler, that SGI stays active and pending in the redistributor (`ISACTIVER0` and `ISPENDR0` read 0x80 through `/dev/mem`). End the run from the main loop, never inside the handler, and clear both bits at start. Source: `docs/experiments/2026-10-24-am62l-linux-zephyr-link.md`.

## Building and running software on the board

### How do I build a kernel module on the board?

The board has gcc 15.3 but no kernel headers, flex or bison. Copy the SDK kernel source to the board (about 200 MB without `drivers/*.c`), put the board's `/proc/config.gz` in a build folder with `CONFIG_LOCALVERSION` set so it matches `uname -r` and `LOCALVERSION_AUTO` off, supply `flex` and `bison` as scripts that copy lexer and parser output generated elsewhere, run `make O=... ARCH=arm64 modules_prepare`, then `KBUILD_MODPOST_WARN=1 make ... M=... modules`. `insmod` accepts it because MODVERSIONS is off. Source: `am62l-evm/rpmsg/`.

### The board shell says `syntax error near unexpected token` for a pipe in parentheses.

The board's `sh` is not bash; send plain pipelines or a script. Root ssh works from your computer at the board's DHCP address. Source: same page.

### whisper.cpp or llama.cpp builds take hours on the board.

Two A53 cores: whisper.cpp about 1 h, llama.cpp about 2.5 h with `-j2`. Stop the build processes with `kill -STOP` while measuring; they cannot run beside a benchmark. Do not `pkill -f` a pattern that appears in your own ssh command line. Source: `docs/experiments/2026-10-24-am62l-edge-ai-cpu.md`.

## Graphics, games and controllers

### What can the AM62L draw on an HDMI monitor with no GPU?

LVGL 9.3 on fbdev drew a fixed 1080p scene at 54 fps (30 percent of both cores), LVGL on DRM at 18 fps, Slint's software renderer at about 42 fps. Use fbdev for LVGL unless you need vsync. Source: `docs/experiments/2026-10-24-am62l-hmi-shootout.md`.

### Chocolate Doom on the AM62L runs at 6 fps. How do I speed it up?

SDL's `kmsdrm` driver, and SDL on Weston, both end in Mesa llvmpipe (software OpenGL) for the scaler: a timedemo ran 6.5 fps on Weston with the pixman renderer and about 6 fps on `kmsdrm`, with two llvmpipe threads at 50 to 80 percent. SDL's software renderer cannot reach `kmsdrm`. Use a port that writes the frame buffer directly (doomgeneric style), as the LVGL fbdev row does. Source: `docs/experiments/2026-10-24-am62l-doom-controller.md`.

### A wired PS4 controller is `Sony Computer Entertainment Wireless Controller` on the AM62L. Does it work?

Yes through `hid-generic`: `/dev/input/event1` reports left stick `ABS_X`/`ABS_Y` (0 to 255, centered near 120, up is a low `ABS_Y`), the face buttons `BTN_SOUTH`/`BTN_EAST`/`BTN_C`/`BTN_NORTH`, and `BTN_MODE` for the PS button. No PlayStation driver is needed for buttons and sticks (rumble, LEDs and the motion sensor need `hid-playstation`).

### The kernel has no driver for a DualSense or a DualShock 4.

`HID_PLAYSTATION`, `HID_SONY` and `INPUT_UINPUT` are not set. Build `hid-playstation.ko` and `led-class-multicolor.ko` on the board as in the module FAQ above, using the sources from the `ti-linux-6.18.y` branch, then `insmod` both (the second first). A wired DualShock 4 falls back to `hid-generic`. Source: `docs/experiments/2026-10-24-am62l-sd-card-and-ps5-driver.md`.

### RetroArch in the showcase ran a Game Boy game at 48 fps (10.4 fps at 1080p). How do I get 60 fps and SNES or PlayStation speed?

Skip X and the container. A libretro frontend that writes straight to DRM/KMS (`am62l-evm/lean/lean_fe.c`) ran the same Gambatte core at 60 fps in both modes, Snes9x 2005 at 60 fps up to 1920x1080 and PCSX-ReARMed at 60 fps on a PlayStation test program. The slowdown was probably Mesa llvmpipe scaling on two cores, not the emulator; that is inferred from the frame rates and the setup, not profiled, and the 48 fps and 10.4 fps showcase figures are one run each (n=1). The display plane cannot scale, so scale integer ratios on the CPU. Source: `docs/experiments/2026-11-01-am62l-lean-emulation.md`.

### Snes9x 2010 will not build: `tile.c` takes more than 14 minutes. What now?

Use Snes9x 2005 (libretro, commit a79dfe9), which builds on the board in about 3 minutes. On GCC 15.3 the Snes9x 2010 build sat on `src/tile.c` at `-O2` for over 14 minutes and 800 MB (observed 2026-11-01, not saved) and was stopped. No other compiler or flag was tried. Source: `docs/experiments/2026-11-01-am62l-lean-emulation.md`.

### `lean_fe` prints `no 640x480 mode` or `card0: Permission denied`.

For `no 640x480 mode`, the connector lists no such mode: run `modetest -M tidss` and pick a listed one. For `card0: Permission denied` (or a picture that does not change), another program owns the display: `sh am62l-evm/showcase/run.sh stop` and `systemctl stop ti-lvgl-demo`, then run as root from a text console. Source: `docs/experiments/2026-11-01-am62l-lean-emulation.md`.

### `SetPlane ... failed: Invalid argument` when scaling 2x, 3x or 4x on the display plane.

Use the default `-s sw`. The tidss driver exposes one plane (id 35, primary) with no scaling property: a 1:1 `drmModeSetPlane` works, and every larger destination returns `EINVAL`. The plane id and the raw error were observed 2026-11-01, not saved; the `not_supported` row in `data/results/am62l-evm.csv` records the result. The driver exposes no scaler; whether the display hardware has one was not checked. Integer scaling on the CPU costs 0.35 ms at 640x480 and 1.3 to 1.9 ms at 1080p. Source: `docs/experiments/2026-11-01-am62l-lean-emulation.md`.

### PlayStation (PCSX-ReARMed) ignores the gamepad in `lean_fe`.

Not solved. Three tries (port device set, bitmask polling, button pulses) registered no input in the PlayStation test program, so the benchmark ran at its default 100 triangles; the tries were observed 2026-11-01, not saved. SNES button events do reach Snes9x 2005 (the latency row used a virtual pad); a real DualShock 4 on the TV was not checked. Source: `docs/experiments/2026-11-01-am62l-lean-emulation.md`.

### Games do not keep their save files after the picker restarts them.

`lean_fe` does not write saves: it never calls `retro_get_memory_data`, so progress is lost on restart. Not fixed yet. Source: `docs/experiments/2026-11-01-am62l-lean-emulation.md`.

### How long from pressing a button to the frame on HDMI in `lean_fe`?

Mean 31.9 ms over 121 presses at 1080p with audio, fastest 16.6 ms, slowest 155.9 ms (`emu_input_ms` in `data/results/am62l-evm.csv`, one run). The presses came from a virtual pad made with uinput, so a real pad adds about 4 ms of USB poll and the TV's delay is not included. Input is read once at the start of each frame, so the floor is one frame (16.7 ms). The 155.9 ms stall is rare. No trace was kept. Source: `docs/experiments/2026-11-01-am62l-lean-emulation.md`.

### Is the `lean_fe` picture really on the HDMI monitor?

Not looked at. The lab camera was down on 2026-11-01, so the panel was not photographed. What backs it: the connector reports connected, every page flip returned a vblank event at 60.00 Hz, and a frame dumped from the core shows the Mode 7 scene drawn correctly. A photo of the monitor would settle it. Source: `docs/experiments/2026-11-01-am62l-lean-emulation.md`.

### A `lean_fe` matrix row printed no result line (empty `run1`).

The first run of the 1080p free-run row in `am62l-evm/lean/matrix-2026-11-01.txt` printed nothing. Runs 2 and 3 read 191.19 and 191.84 fps; three reruns, saved as the `rerun` lines at the end of the same file, gave 193.94, 191.75 and 194.33 fps, and the `emu_fps` row in `data/results/am62l-evm.csv` quotes those. Source: `docs/experiments/2026-11-01-am62l-lean-emulation.md`.

### Does the `lean_fe` sound actually play out of the speaker?

Not checked. ALSA accepted the audio stream with no dropped frames and no underruns in the matrix runs, but nobody listened at the codec on 2026-11-01. Source: `docs/experiments/2026-11-01-am62l-lean-emulation.md`.

### Do commercial SNES or PlayStation games run at 60 fps on the AM62L?

Not measured. Only free homebrew and test programs were run. The heaviest SNES program used 3.6 ms of the 16.7 ms frame, so a commercial title would need to cost about 4.6 times more per frame to drop below 60 fps; that is arithmetic on the measured number, not a run. The PlayStation test program does not stress the software GPU, and no disc image was tried. Source: `docs/experiments/2026-11-01-am62l-lean-emulation.md`.

<!-- recovery:start -->
## When the board stops answering

Checked 2026-12-31. Before flashing a risky image, run `python3 tools/preflight_image.py <board id> <image.out>`. Narrative and commands: `docs/remote-board-recovery.md`.

How it locks up:

- No bootable SD card: the boot ROM waits silently on the shipped SD-primary setting (`am62l-evm/FAQ.md`)
- After jailhouse disable and reboot, UART boot sends tiboot3.bin but SPL never pings for tispl.bin (330 s, three tries) (`am62l-evm/AGENTS.md`, `docs/experiments/2026-10-22-am62l-jailhouse.md`, 2026-10-22)
- A UART boot sent more than 5 minutes after power gets receiver cancelled; a cut-off transfer leaves the ROM silent for about 4 minutes (`am62l-evm/AGENTS.md`, `am62l-evm/FAQ.md`, 2026-10-24)
- booti without setenv bootargs prints Starting kernel and nothing else (`am62l-evm/AGENTS.md`)
- SD boot stalls after BL1 (console: ROM C, BL1 notices, ENTERING WFI, then silence, repeating) when SW4 is left in a no-boot setting and the card is not pushed in; U-Boot then prints MMC: no card present while the boot ROM still reads the card (`am62l-evm/FAQ.md`, `docs/experiments/2026-10-24-am62l-sd-boot-stall.md`, 2026-10-24)
- Neither the board's XDS110 nor its FTDI serial ports appeared on the Mac's USB bus (2026-12-20): not on any hub port, no ioreg entry, no serial device, while every hub port was powered and the neighbors enumerated; cause: the debug-port micro-USB cable (a swapped cable enumerated at once, 2026-12-21) (`docs/experiments/2026-12-20-hands-free-recovery.md`, 2026-12-20)
- Board powered on J17 with no USB cables for hours: Linux console silent on all four FTDI ports, not on the network; a System Reset over JTAG did not bring the console back (`docs/experiments/2026-12-20-hands-free-recovery.md`, 2026-12-21)
- A Zephyr image started from U-Boot with go 0x82000000 (caches off) ran to its end; afterwards every DSLite connect (CortexA53_0 and SMS_CM4_0_TIFS) fails with -1170 Unable to access the DAP although the JTAG scan passes, so reset.sh cannot reset it, and an XDS110 reset-line toggle or assert/deassert brings no console output (`docs/research/forum-queue/evidence/2026-12-20-other-zephyr-126087/board/`, `am62l-evm/logs/2026-12-21-queue/ladder/`, 2026-12-21)
- A plain reboot from SD-boot Linux (ssh 'reboot', board up 45 min after a J17 power cycle) ends at 'reboot: Restarting system' and the board never comes back: no U-Boot, console silent for 8 minutes, the nowayout watchdog did not reset it; afterwards DSLite connects fail with -1170 Unable to access the DAP; seen again 2026-12-21 at about 16:27 with ssh 'sync; systemctl reboot' between Zephyr runs (`am62l-evm/logs/2026-12-21-queue/run2/`, `docs/research/forum-queue/evidence/2026-12-20-other-zephyr-127237/board/`, 2026-12-21)
- After a Linux `systemctl reboot` (zreset.sh) at 16:2x, the console stays silent and reset.sh (DSLite System Reset) gives -1170, though the JTAG ladder scan passes; cause not found, a J17 power cycle is the open step (`docs/research/forum-queue/evidence/2026-12-20-other-zephyr-127237/board`, 2026-12-21)
- A reset through the Linux watchdog (ssh 'sync; echo 1 > /dev/watchdog0', board up about 4 h) left the console silent with no ping; DSLite System Reset then gave -1170. Cause unexplained; whether the watchdog expired was not seen (`docs/research/forum-queue/evidence/2026-12-23-zephyr-127237/board/linux-reset-attempt.txt`, 2026-12-23)
- kexec from a test kernel back into the card's kernel panics in early boot (undefined instruction from its_init) and the console went silent; a DSLite System Reset and an xds110reset toggle brought nothing back; seen once (`docs/research/forum-queue/evidence/2026-12-31-am62l-upstream/how.md`, 2026-12-31)

Find the state, then use its proven methods, remote first. Remote means the Mac does it with the board in place; hands means a person unplugs, presses or moves something.

| Method | Remote or hands | Status | Evidence |
|---|---|---|---|
| reboot from default Linux returns to the ROM ping | remote | proven | `am62l-evm/README.md`, date not recorded |
| End the Zephyr test image with sys_reboot(SYS_REBOOT_COLD) (PSCI SYSTEM_RESET through TF-A); the board comes back through SD boot to Linux (3 of 3 runs: TF-A BL1 0.6 s after the call, Linux login 32 s later; replaces reset.sh between Zephyr images (reset.sh gets -1170 after a go image). Image: base tree d136fb1bb1c, CONFIG_REBOOT=y, PSCI on by default; 28 of 28 more on 2026-12-31, the reset called in the middle of an I2C read) | remote | proven | `am62l-evm/logs/2026-12-21-reset-route/`, `docs/research/forum-queue/evidence/2026-12-31-zephyr-i2c-omap-stuck/how.md`, 2026-12-21 |
| ssh 'systemctl reboot' from SD-boot Linux within 10 minutes of a J17 power cycle returns to U-Boot (3 of 3 (uptime 1 to 9 min); the hang at 'Restarting system' was seen after 45 min up and after the queue's workloads, so the hang is not yet tied to a cause) | remote | proven | `am62l-evm/logs/2026-12-21-reset-route/`, 2026-12-21 |
| U-Boot reset command at the => prompt (PSCI SYSTEM_RESET through TF-A) returns through SD boot without hands (4 of 4: upstream U-Boot with the AM62L v4 series and TF-A v2.16.0 (2 resets on image A, 2 on image B, the last one into the SDK 12.01 chain to a Linux login in 27.7 s); TF-A BL1 0.53 to 0.54 s after reset, autoboot prompt 4.8 to 5.3 s after. Use it to change boot files from a U-Boot prompt (fatwrite) instead of a J17 cycle) | remote | proven | `docs/research/forum-queue/evidence/2026-12-21-other-uboot-am62l-base/board/`, 2026-12-21 |
| Avoid Linux reboots between Zephyr runs: am62l-evm/tools/run_image_fast.py catches the U-Boot autoboot right after the image's own PSCI cold reboot (Ctrl-C, then a space every 100 ms) and loads the next image with loady (43 runs in a row on 2026-12-21, each caught on the first try, about 1:50 per 60 s listen. For U-Boot tftpboot, `dhcp: am65_cpsw_start end error` means eth0 is CPSW port@1, which has no cable: `setenv ethact ethernet@8000000port@2` fixes it (2026-12-22)) | remote | proven | `docs/research/forum-queue/evidence/2026-12-20-other-zephyr-127348/board/`, `docs/research/forum-queue/evidence/2026-12-20-other-zephyr-127276/board/`, 2026-12-21 |
| Load a Zephyr A53 image in 2.3 s instead of 23.8 s: am62l-evm/tools/run_image_fast2.py sends `loady 0x82000000 3000000`, switches the Mac's FT4232H port to 3 Mbaud for the transfer and back to 115200 for U-Boot's ESC; run the trials back to back, because after a pause the board has already booted Linux and the runner falls back to a Linux reboot (9 of 9 loads 2.3 s, test cycle 41.5 s against 97 s through a Linux reboot; test output identical to the 115200 route. TFTP over port@2 moves the image in 0.16 to 0.19 s but DHCP adds about 15 s. If U-Boot is left in loady at 3 Mbaud, send CAN five times at 3 Mbaud, then ESC and Ctrl-C at 115200) | remote | proven | `am62l-evm/logs/fast-load/`, 2026-12-22 |
| Unplug and replug J17 (full power cycle); SW7 warm reset does not re-read the boot switches (clears the SPL silence after jailhouse disable; cause not found; also cleared a silent console after a JTAG System Reset failed (2026-12-21: U-Boot and Linux at about 40 s); and the silence after the Linux watchdog reset (2026-12-30: Linux login on the console); and the silence after a kexec panic (2026-12-31)) | hands | proven | `am62l-evm/AGENTS.md`, `am62l-evm/FAQ.md`, `am62l-evm/logs/2026-12-31-j17-recover/boot-console.txt`, `docs/research/forum-queue/evidence/2026-12-31-am62l-upstream/how.md`, date not recorded |
| UART boot: SW3.4 ON, 3.3 ON, 3.2 ON, 3.1 OFF, power cycle, uart_boot.py, plug J17 (about 7 minutes to the U-Boot prompt) | hands | proven | `am62l-evm/AGENTS.md`, 2026-10-22 |
| Boot from the micro-SD slot: SW4 ON ON OFF OFF OFF OFF ON OFF, SW2 OFF ON OFF OFF, SW3 all OFF, push the card fully in, full power cycle; if U-Boot shows MMC: no card present, seat the card, then mmc rescan and boot (119 GB card with the SDK 12.01 default image reached login after seating the card; the 2026-10-22 timeouts were with a different card) | hands | proven | `am62l-evm/FAQ.md`, `docs/experiments/2026-10-24-am62l-sd-boot-stall.md`, 2026-10-24 |

Do not: uhubctl cycle of the J17 power port (not possible on this bench: J17 is a USB-C PD supply, not on any switchable hub port (uhubctl list 2026-12-21 shows only the XDS110 on 0-1 port 1 and the FTDI on 0-1.4.4 port 1, which carry data, not board power); `am62l-evm/logs/2026-12-21-queue/ladder/`, 2026-12-21); Reset through the Linux watchdog (echo 1 > /dev/watchdog0) to reach U-Boot without a Linux reboot (the board went silent; unplug J17 for 30 s; `docs/research/forum-queue/evidence/2026-12-23-zephyr-127237/board/linux-reset-attempt.txt`, 2026-12-23).

<details>
<summary>Also tried, did not work (6)</summary>

| Method | Remote or hands | Status | Evidence |
|---|---|---|---|
| tools/frl/recover_ladder.py --serial <probe serial>: enumerate (ioreg, uhubctl), then the JTAG scan, reset line and port-cycle rungs (stopped at rung 1 (verdict NO-PROBE): with no probe on the bus no software rung can act; the probe and the serial ports sit on the board, so the board is unpowered or its USB cable is off; the one action is hands: plug in J17 (and check the USB cable on J7)) | remote | failed | `docs/experiments/2026-12-20-hands-free-recovery.md`, 2026-12-20 |
| am62l-evm/tools/reset.sh (DSLite System Reset) after a Zephyr go image has run (-1170 on every connect; recover_ladder.py says UP (scan passes), xds110reset toggle and assert/deassert give no console output in 30 s; the Zephyr run plans that reset between images with reset.sh need a J17 power cycle per image instead) | remote | failed | `am62l-evm/logs/2026-12-21-queue/ladder/`, 2026-12-21 |
| System Reset over JTAG (am62l-evm/tools/reset.sh) after a Linux reboot hung at Restarting system (-1170 Unable to access the DAP on CortexA53_0; console BREAK + SysRq b also brought nothing (the kernel had already handed off to PSCI)) | remote | failed | `am62l-evm/logs/2026-12-21-queue/run2/`, 2026-12-21 |
| reboot from SD-boot Linux (ssh 'reboot') returns to U-Boot (hung after 'reboot: Restarting system'; the queue's run 1 saw systemctl reboot work once the same day) | remote | failed | `am62l-evm/logs/2026-12-21-queue/run2/`, 2026-12-21 |
| Reset line through the probe (xds110reset -a toggle -d 300) after the Linux watchdog lockup (0 console bytes in 60 s and DSLite still gives -1170, although the JTAG scan passes; unplug J17 for 30 s) | remote | failed | `am62l-evm/logs/2026-12-29-recover/attempt.txt`, 2026-12-29 |
| tools/frl/recover_ladder.py --no-cycle after the Linux watchdog lockup (the ladder reports UP because the JTAG scan passes, but the console stays silent and the debug port is unreachable; a passing scan does not mean the chip runs) | remote | failed | `am62l-evm/logs/2026-12-29-recover/attempt.txt`, 2026-12-29 |

</details>

<!-- recovery:end -->
