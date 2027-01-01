# TI LP-MSPM0C1104 LaunchPad on a Mac: errors and fixes

Checked 2026-10-08 to 2026-10-25 on one LP-MSPM0C1104. Terms: [docs/vocab.md](../docs/vocab.md). 1 kB = 1,024 bytes.

## Examples and the out-of-box image

### TI's blink example builds and flashes, but the LED does not blink

Check the board version printed on it. The red LED moved between board versions: version E2 wires it to pin PA4, version E3 and later to PA22 (user guide SLAU908B, Table 2-1, jumper J7). The SDK's `gpio_toggle_output` README for this board says "Example requires Rev E3 or later of the MSPM0C1104 LaunchPad" and toggles PA22. On an E2 board, change the LED pin to PA4 in `gpio_toggle_output.syscfg`, or watch PA22 on header J1 pin 8 instead. Jumper J7 must be on for the LED to light at all.

### The LED blinks before anything is flashed

Yes. The shipped out-of-box image blinks the red LED (PA22) about every 0.5 s; pressing the S2 button changes its mode. A pin read three times a second apart can show a steady level for a blinking LED, so sample well under the blink period: 25 ms works, read through the debugger without halting the chip.

## Memory, timing and benchmarks

### Will an edge AI model fit the MSPM0C1104

Not the room-occupancy models in this repo: the smallest needs 1.2 kB of RAM for its buffers and the chip has 1 kB. That is a link-only result from 2026-10-08, before the board arrived, for these models as built; BitNetMCU's 1k handwritten-digit model does link (7.2 kB of code, 804 B of RAM).

### The cycle counter reads zero on the MSPM0C1104

SysTick does nothing on this chip. The SDK header `mspm0c110x.h` names `SysTick_IRQn`, but reading the SysTick registers with a debugger (`mdw 0xE000E010 4`) gives `0 0 0 0` and a write to LOAD and CTRL does not stick, so the cycle counter used on the other MSPM0 boards in this repo reads zero. Use a general-purpose timer on the CPU clock instead: start TIMG8 as a free-running 16-bit counter (clock `DL_TIMER_CLOCK_BUSCLK`, no divide). Checked against `delay_cycles(30000)`, it reads 30,010 counts. It wraps every 66k cycles, so time only spans shorter than that.

### A register write right after I power up a peripheral has no effect

Wait before the first write. After setting a peripheral's PWREN bit, the technical reference manual (SLAU893C, section 2.2.6) asks for at least 4 cycles of ULPCLK, the bus clock for the timers, before you touch its other registers. On this board at 24 MHz, a write to TIMG14's CLKDIV or CLKSEL 0 or 1 `nop` after the PWREN write was lost, with no error. After 2 to 8 `nop`s it stuck, the same in 3 of 3 runs (2026-12-31). Use 4 or more. Measured on TIMG14 only.

### The reduced CoreMark builds link but hard fault

The cause was not found, so do not report a CoreMark score for this chip from these builds. The 400-byte and 200-byte data-set builds link and flash, then stop in a hard fault inside `core_bench_list` with the stack pointer below the start of RAM (`0x1FFFFF30`), even with a 920-byte stack and 10 iterations. RAM painted with `0xA5A5A5A5` before the run shows the whole stack used. The standard 2 kB build does not link at all.

### How do I keep a HardFault record on the 1 kB chip?

Use `ports/crashdump-mspm0/` with `-DCRASHDUMP_STACK_WORDS=8 -DCRASHDUMP_CRASH_STACK_BYTES=160`. The kit's RAM block is then 392 B of the 1 kB instead of 584 B. Print the crash-stack bytes used after each fault (the example's `STK` line: 116 of 160 B here) and keep a margin of about 40 B. What you give up: the saved stack shrinks from 32 to 8 words, so the decoder lists fewer return addresses; function names from pc and lr are the same (`ports/crashdump-mspm0/SMALL-PARTS.md`, `ports/crashdump-mspm0/logs/final-mspm0c1104/run-summary-small.txt`).

### The stack-overflow test prints nothing for up to a minute. Is the chip locked up?

No. The RAM starts at 0x20000000, yet the recorded stack pointer is just below address 0, and why the overflow takes so long was not traced; the chip then reset itself and the record came back 3 of 3 in each build, with a wait of up to 60 s (`ports/crashdump-mspm0/logs/final-mspm0c1104/SUMMARY.md`).

## Connecting, flashing and recovery

### OpenOCD says "Could not find MEM-AP" and DSLite "Connection to MSPM0 core failed", but the chip's ID still reads

Halt the core through the power access port, then reflash. If the program in flash faults before `main` (for example a write that stopped short), the fault handler faults too, and the chip resets itself in a loop (TRM SLAU893C section 3.3.3). The memory port is never up for long, and a reset pulse only restarts the loop; this chip has no ROM bootloader to fall back to. First check OpenOCD's `nRESET =` line: if it reads 0, the probe is holding the reset pin from an earlier run, and `adapter deassert srst` releases it.

Then run TI's wait-for-debug writes from CCStudio's `mspm0c1104.gel` on the power access port (AP4), which holds the core in reset with the memory port up. Set a vector catch, release the hold, and the core stops at its first instruction. Nothing is written to flash. Save this as `recover_halt.tcl` (it needs OpenOCD with the XDS110 interface file `interface/xds110.cfg`; set your probe serial):

```text
proc c1104_rd {addr} { c1104.dap apreg 0 0x0 0x23000002; c1104.dap apreg 0 0x4 $addr; return [c1104.dap apreg 0 0xC] }
proc c1104_wr {addr v} { c1104.dap apreg 0 0x0 0x23000002; c1104.dap apreg 0 0x4 $addr; c1104.dap apreg 0 0xC $v }
proc c1104_release_nrst {} { adapter deassert srst; sleep 500 }
proc c1104_halt {} {
  for {set i 0} {$i < 10} {incr i} {
    c1104.dap apreg 4 0xF0 [expr {[c1104.dap apreg 4 0xF0] | 1}]
    c1104.dap apreg 4 0x00 [expr {[c1104.dap apreg 4 0x00] | 0x4000}]
    c1104.dap apreg 4 0xF0 [expr {[c1104.dap apreg 4 0xF0] | 1}]
  }
  sleep 100
  c1104_wr 0xE000EDF0 0xA05F0001
  c1104_wr 0xE000EDFC 0x00000001
  c1104.dap apreg 4 0x00 [expr {[c1104.dap apreg 4 0x00] & ~0x4000}]
  sleep 100
  echo [format "DHCSR 0x%08X (bit 17 set = halted)" [c1104_rd 0xE000EDF0]]
}
```

```bash
openocd -f interface/xds110.cfg -c "adapter serial <probe-serial>" -c "transport select swd; adapter speed 100; reset_config srst_only srst_nogate" -c "swd newdap c1104 cpu -expected-id 0; dap create c1104.dap -chain-position c1104.cpu" -f recover_halt.tcl -c init -c c1104_release_nrst -c c1104_halt -c shutdown
```

If the last line shows DHCSR with bit 17 set, the core is halted. Program with the normal target file, but skip its examine-start hook, which pulses a system reset:

```bash
openocd -f interface/xds110.cfg -c "adapter serial <probe-serial>" -c "adapter speed 100; reset_config srst_only srst_nogate" -c "set DAP_SWD_ID 0x6ba02477" -f target/ti_mspm0.cfg -c "mspm0x.cpu configure -event examine-start {}" -c init -c halt -c "flash write_image erase image.bin 0x0 bin" -c "verify_image image.bin 0x0 bin" -c "mww 0xE000EDFC 0" -c "mww 0xE000EDF0 0xA05F0000" -c mspm0_board_reset -c shutdown
```

Checked on 2026-10-19 with xPack OpenOCD 0.12.0+dev. In this form, with `-chain-position` (the older `-tap` is refused by xPack 0.12.0+dev-02228) and the XDS110 interface file, the halt reported DHCSR 0x03030003 and DFSR 0x8 in 3 of 3 runs on 2026-12-14 on a healthy board (`ports/swd-production-c1104/logs/recover1-halt.log`); both commands are the ones in `ports/swd-production-c1104/host/recover_program.sh`.

### After a flash with `flash write_image erase` or `program`, bytes past the new image are the old image's. Why?

Only the 1 kB sectors the image touches are erased. After a 424-byte blink, 4.2 kB of the 15.6 kB past the image read 0xFF (`ports/swd-production-c1104/logs/leftover-bytes.txt`, 2026-12-14).

### The board stopped answering after a ported example ran

If you see `Could not find MEM-AP to control the core` after running a G3507 DriverLib example moved to the C1104 (seen with `tima_timer_mode_pwm_dead_band` on 2026-10-24), try the halt above first. If the core never halts, the program faults on every boot: the boot diagnostic register (CFG-AP BOOTDIAG) cycles through values such as 0x07, which CCStudio's GEL reads as a nested exception, and the loop resets the debug logic, so no halt sticks and a USB unplug does not help. Then the way back is TI's DSSM factory reset (mailbox command 0x020A, OpenOCD's `mspm0_factory_reset`): it erases main flash and resets NONMAIN to TI's defaults, so save what you can first. Write `data/oob-flash.bin` (the shipped image, in this folder) back with OpenOCD and start it with an nRST board reset (`mspm0_board_reset`); a `reset run` from the halted state left the core in HardFault. Keep a flash backup before any ported example and run the images that end in a reset (a PWM or timer example) last. The cause of the loop is not established. The same recovery worked after two more ported examples on 2026-10-25.

### A DSSM mass erase does nothing on the MSPM0C1104

The C1104 does not respond to it. CCStudio's `mspm0c1104.gel` says "Mass Erase is not available for this device", and the TRM's NONMAIN layout for this chip (Type B) has a factory reset policy only. The boot ROM reads 0x020C from the mailbox and never answers (seen on 2026-10-15 and again after a replug). Factory reset (0x020A) is the command TI documents for this chip. It erases main flash and resets NONMAIN, and it recovered the board in the entry above.

### The probe says its firmware needs updating

Not for OpenOCD or DSLite here. This board's probe shipped with firmware 3.0.0.26 and read 3.0.0.43 on 2026-10-19. DSLite prints `Warning: A firmware update is required for the XDS110 probe. The current firmware is version 3.0.0.26. The probe must be upgraded to firmware version 3.0.0.43` on every call and still reads, flashes and verifies; OpenOCD printed no warning. If a tool refuses to connect instead, `xdsdfu -I <serial> -m` then `xdsdfu -I 00000000 -f firmware_3.0.0.43.bin -s <serial> -r`, run from `/Applications/ti/ccs2101/ccs/ccs_base/common/uscif/xds110/`.

## STM32 HAL code on this board

### Does ST HAL code run in the LP-MSPM0C1104's 1 kB of RAM?

Yes for GPIO, EXTI on pins 0 to 15, UART blocking and interrupt, timers, the internal temperature channel, CRC, DMA copy and the watchdog; no for UART DMA, I2C and SPI; flash erase and program work with a big enough stack. A trimmed self-test gave 13 PASS, 0 FAIL, 1 SKIP in the first boot (and 1 PASS in the watchdog boot) of each of 3 logs, the flash row included. The tick comes from TIMG14 because SysTick does nothing here, `printf` is the layer's own because TI's needs a 2 kB heap, and the SysConfig stack of 64 bytes needs raising (`FR_STACK=312` for this self-test with the flash row). Pins, timers and sizes: `portability/shim/stm32hal_on_mspm0/PERIPHERALS-mspm0c1104.md` and `portability/shim/stm32hal_on_mspm0/SIZES.md`; logs: `portability/shim/stm32hal_on_mspm0/logs/mspm0c1104/`.

### Why does ST's TIM_TimeBase example print nothing on the LP-MSPM0C1104 after a good flash?

The stack overflowed and the program sits in a hard fault. Halt the core and compare the stack pointer with the linker map before suspecting the console or the probe. On 2026-12-12 the image flashed and read back, the console stayed silent for 20 s and PA22 never changed in 120 reads; a halt showed a hard fault active (xPSR `0x21000003`, ICSR `0x00420003`) with the stack pointer at `0x20000228`, inside `.bss`, where the map puts the stack at `0x20000300` to `0x20000400`. The layer's own RAM grew after 2026-12-08 (`.data` is 0x17C bytes; 0x341 of the chip's 0x400 are used), and the same example printed its toggles on 2026-12-08. The layer's self-test image boots and prints on the same board the same day, so the board is fine. Fixed 2026-12-12. The cause was the size of two ST structures that ST's own code keeps on the stack: the layer's `RCC_OscInitTypeDef` held every STM32 family's fields (196 bytes, a 256-byte frame in `SystemClock_Config`) and its `RCC_PeriphCLKInitTypeDef` about 660 bytes (an 800-byte frame in `HAL_LPTIM_MspInit` of `st_lptim_pulsecounter`, which a halt found in a hard fault with the stack pointer at `0x200000a8`). On the two small chips the layer now leaves out the fields of the larger families (frames of 160 and 240 bytes), and the two examples are built with 416 and 520 bytes of stack. Both print their toggles in 3 of 3 runs and the self-test passes 3 of 3 (14 pass, 1 skip). A program that fills one of the left-out fields (second PLL, H7 or U5 oscillators, SAI or SDMMC kernel clocks) does not compile for this chip. Logs: `portability/shim/stm32hal_on_mspm0/logs/mspm0c1104/silent-cause-2026-12-12/`, `portability/shim/stm32hal_on_mspm0/logs/mspm0c1104/stack-fix-2026-12-12/`.

### Why did the HAL flash erase fault on this chip, and what if it returns an error now?

The stack had overflowed onto DriverLib's RAM copy of the flash routine. The erase stopped the core in the default handler on 2026-12-08, the stacked program counter inside the routine that runs from RAM. The linker puts that 96-byte copy (`.TI.ramfunc`) just below the stack, the self-test used about 260 bytes of a 256-byte stack, and a read of the RAM showed return addresses where the code should be. Fix: more stack (`FR_STACK=312`) and a program that does not go deeper; the layer now compares the RAM copy with its flash image before each flash call and returns `HAL_ERROR` (`HAL_FLASH_GetError()` 7) when it was overwritten. Sector 15 (0x3C00) erased, programmed and read back in 3 of 3 logs (`portability/shim/stm32hal_on_mspm0/logs/mspm0c1104/selftest_small-postfix-run1.log`, T12; T18 shows 52 stack bytes untouched). Nothing needed recovery at any point: the debugger attached and a normal flash cleared the stop.

## Class B self tests

### How do I get the hardware CRC to match a host value?

The hardware CRC on this chip is 16-bit (polynomial 0x1021, seed 0xFFFF, bytes fed in flash order). A host script reproduces TI's example vector (words 5812 3B4A FECA 0C74 842F 0000 give 5B56) and the CRC of the whole image, matched by the chip's own result 1EDC in 3 of 3 runs (`ports/classb-c1104/patch_crc.py`, `ports/classb-c1104/logs/run-summary.txt`).

### The frequency clock counter reads a ratio, not a frequency. How far is SYSOSC from nominal?

SYSOSC drift against the Mac clock is a separate measurement. Both were taken in one image: SYSOSC 24,138,971 to 24,139,824 Hz (+5,790 to +5,826 ppm) by the Mac over 90 s, 3 of 3 runs; the counter reads 23,434 to 23,435 per 32 reference periods, a ratio of 732.31 to 732.35 against 732.42 nominal, so the 32 kHz oscillator is at about 32,962 Hz. Two clocks that are both 0.6 percent fast give a nominal-looking ratio (`ports/classb-c1104/logs/clock-summary.txt`). Data sheet SLASF90E 7.9.1 and 7.9.2: SYSOSC within 2.5 percent without the correction loop (-40 to 125 C), 32 kHz oscillator within 3 percent up to 85 C and 5 percent up to 125 C.

### What limit should a Class B clock test use?

6 percent or more up to 85 C and 8 percent or more up to 125 C. A test that counts SYSOSC against the 32 kHz oscillator sees a stopped or grossly wrong clock, not a SYSOSC error up to the pass limit plus the reference's own error (about 8 percent with a 5 percent limit to 85 C, about 10 percent to 125 C), and not both oscillators moving together. A good chip can differ by 5.5 percent to 85 C and 7.5 percent to 125 C (data sheet, plain differences) (`ports/classb-c1104/README.md`).

<!-- recovery:start -->
## When the board stops answering

Checked 2026-12-14. Before flashing a risky image, run `python3 tools/preflight_image.py <board id> <image.out>`. Narrative and commands: `docs/remote-board-recovery.md`.

How it locks up:

- State "reset loop": A program that faults before main (a write that stopped short): the fault handler faults too and the chip resets in a loop; MEM-AP is up only briefly. The chip has no ROM bootloader (TRM SLAU893C Table 1-6, no BSL support) (`docs/experiments/2026-10-19-mspm0c1104-lockout-root-cause.md`, `mspm0c1104/FAQ.md`, 2026-10-19)
- State "nRST left held": The probe left nRST held low after a connect under reset; every connect fails until it is released (`docs/experiments/2026-10-19-mspm0c1104-lockout-root-cause.md`, 2026-10-19)
- State "debug port answers, core never examined": Second lockout after the ported tima_timer_mode_pwm_dead_band: the debug port answers, BOOTDIAG cycles (0x07 = nested exception, CCStudio GEL) and the loop resets the debug logic too, so AP0 flickers and power-AP holds do not stick; restored 2026-10-24 by DSSM factory reset (`mspm0c1104/AGENTS.md`, 2026-10-24)
- State "debug port answers, core never examined": Third lockout after the ported smbus_smbus_controller (G3507 port): the debug port answers (DPIDR 0x6ba02477), the core is not examined (CPUID reads 0x0), the same signature as the second lockout; restored 2026-10-25 by DSSM factory reset, oob-flash.bin written back (2026-10-25)
- State "debug port answers, core never examined": Fourth lockout after the ported L1306 spi_controller_internal_loopback_poll (it passed preflight; SPI0 on PA2, PA11, PA16, PA18): repeated external reset, the debug port answers (DPIDR 0x6ba02477) and no MEM-AP is found; recovered the same day by the DSSM factory reset (0x020A), oob-flash.bin written and read back equal, nRST start, PA22 497 ms (2026-10-25)
- HAL flash erase hard-faulted: the stack overwrote DriverLib's RAM-resident flash routine (stack 256 bytes, the self-test needed about 376); cleared by a normal reflash, no erase of the chip (`mspm0c1104/FAQ.md`, `mspm0c1104/AGENTS.md`, 2026-12-08)
- State "probe in its update loader": the board's XDS110 probe sat in the firmware-update boot loader after `xdsdfu -s <serial> -m` was run with several probes plugged in: -s sets a serial and -m acts on the first probe found. The chip's flash was not touched (`cc35x1/build/zephyr-ti-fork/flash-2026-12-13/RESULT.md`, 2026-12-14)

Find the state, then use its proven methods, remote first. Remote means the Mac does it with the board in place; hands means a person unplugs, presses or moves something.

**State: reset loop**

| Method | Remote or hands | Status | Evidence |
|---|---|---|---|
| bench/recover_halt.tcl (wait-for-debug writes, vector catch, halt at first instruction), then program with OpenOCD (for the reset loop) | remote | proven | `mspm0c1104/bench/recover_halt.tcl`, `docs/experiments/2026-10-19-mspm0c1104-lockout-root-cause.md`, 2026-10-19 |

**State: nRST left held**

| Method | Remote or hands | Status | Evidence |
|---|---|---|---|
| Check OpenOCD's nRESET line; if 0, adapter deassert srst (for the held-nRST case) | remote | proven | `docs/experiments/2026-10-19-mspm0c1104-lockout-root-cause.md`, 2026-10-19 |

**State: debug port answers, core never examined**

| Method | Remote or hands | Status | Evidence |
|---|---|---|---|
| DSSM factory reset (0x020A): the command TI documents for this chip, erases main flash and resets NONMAIN; the core may still need the wait-for-debug hold afterwards (second lockout: the ROM answered (RCR 0x0A, RDR 0x00010003), the loop stopped, main flash read all 0xFF and NONMAIN TI's default; then write oob-flash.bin and start with an nRST board reset. Erases main flash; back it up first) | remote | proven | `mspm0c1104/bench/lockout_diag.tcl`, 2026-10-24 |

Do not: DSSM mass erase (0x020C) (the C1104 does not answer it; CCStudio's GEL says mass erase is not available; `mspm0c1104/FAQ.md`, 2026-10-15).

<details>
<summary>Also tried, did not work (5)</summary>

| Method | Remote or hands | Status | Evidence |
|---|---|---|---|
| bench/recover_halt.tcl, about 7 variants and 72 halt-and-program retries (second lockout: DHCSR stays 0, the core never halts) | remote | failed | `mspm0c1104/FAQ.md`, 2026-10-24 |
| Unplug USB for 5 s, replug, run recover_halt.tcl again (one try) (second lockout) | hands | failed | `mspm0c1104/AGENTS.md`, 2026-10-24 |
| uhubctl power cycle of the probe's hub port, 30 s, four times (second lockout; the probe re-enumerated each time, whether VBUS dropped is unknown) | remote | failed | 2026-10-24 |
| DSSM wait-for-debug (0x0206) through the SEC-AP mailbox, then nRST (bench/lockout_diag.tcl c1104_wfd) (second lockout: the ROM answers (RDR 0x00010003) but the loop continues; CPUID reads 0) | remote | failed | `mspm0c1104/bench/lockout_diag.tcl`, 2026-10-24 |
| Power-AP hold as OpenOCD's ti_mspm0.cfg does it (DPREC 0x104008, SPREC 1), 400 writes (second lockout: DPREC reads back its reset value) | remote | failed | 2026-10-24 |

</details>

**State: probe in its update loader**

| Method | Remote or hands | Status | Evidence |
|---|---|---|---|
| xdsdfu -I 00000000 -f firmware_3.0.0.43.bin -s <probe serial> -r puts the probe back in runtime mode; with more than one probe plugged in, never run xdsdfu -m without -I <serial> (enumerates again under its own serial on firmware 3.0.0.43) | remote | proven | `cc35x1/build/zephyr-ti-fork/flash-2026-12-13/RESULT.md`, `docs/frl.md`, 2026-12-14 |

USB hub ports recorded for this board:

- The probe's hub port power cut not checked, 2026-10-24. Four 30 s cycles; the probe re-enumerated each time, whether VBUS dropped was not measured.

Restore: xPack OpenOCD (flash write_image erase, verify_image); back up before every ported example. Regions: main flash (oob-flash.bin); NONMAIN is left as is (factory reset policy only, Type B).

<!-- recovery:end -->
