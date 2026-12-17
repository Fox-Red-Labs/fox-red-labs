# AI assistant notes: TrustZone key and HMAC on the LP-MSPM33C321A

Each line comes from a run; the log is named.

- The secure/non-secure split is set by registers at run time (SAU via TI's `partition.h`, GSC via SysConfig and `DL_GSC_*`); no NONMAIN write is needed (`logs/secure.map`: `BCR_CONFIG` and `BSL_CONFIG` 0 bytes used).
- Build the secure image with `-mcmse -D__SAUREGION_PRESENT=1 -D__ARM_ARCH=8`; the device header does not define the SAU region count, so without the flag the SAU set-up is empty (`src/secure_main.c`, `logs/size.txt` build).
- Link the secure image with `-Wl,--import_cmse_lib_out=implib.o` and the non-secure image against `implib.o`; the veneers are 5 x 8 bytes at 0x1000F800 (`logs/secure.map`).
- The non-secure image lives at 0x00010000 (alias) and SRAM 0x20010000; flash both `.out` files in one DSLite call, which verified (`logs/flash-1.log`, `logs/flash-2.log`).
- A non-secure load from secure flash, secure SRAM or the non-secure alias of secure flash gives a SecureFault with SFSR 0x48 and SFAR equal to the address, not a BusFault (`logs/run1.log` CHK 09 to 11).
- Enable the fault yourself: `SCB->SHCSR |= SCB_SHCSR_SECUREFAULTENA_Msk`; TI's secure startup does not, (`src/secure_main.c` line 132).
- Recover only from AUVIOL with INVEP and INVTRAN clear and a non-secure stacked PC; refuse everything else with a fixed line and a halt (`logs/run1.log` last line).
- `cmse_check_address_range(p, n, CMSE_NONSECURE | CMSE_MPU_READ)` rejected secure pointers, straddling buffers and a buffer past the end of non-secure SRAM, with no fault (`logs/run1.log` CHK 13 to 20).
- Set all four stack limits from the secure side: `__set_MSPLIM`, `__set_PSPLIM`, `__TZ_set_MSPLIM_NS`, `__TZ_set_PSPLIM_NS`; they read back equal (`logs/run1.log` CHK 21, 22).
- Single-pin SysConfig GPIO groups name macros `LED_GRP_PORT`, `LED_GRP_<pin>_PIN` (`out-tz/gen_n/ti_msp_dl_config.h`, build log).
- Trap: never flash past a `tools/preflight_image.py` refusal. The first non-secure image here was flashed past a refusal; the cause was a memory record without the non-secure addresses, fixed in `data/recovery.json` (`aliases`). Both images now pass: `logs/preflight-2026-12-13.log`.
- Use `/usr/bin/python3` for `host/run.py` on the Mac that day: the first `python3` on the path had no pyserial (run command, no log).
- Restore: write the saved main flash as an Intel HEX that also covers the images' footprint (0 to 0x12000) so no secure or non-secure leftovers stay; read-back equal (`logs/restore-readback.log`).
