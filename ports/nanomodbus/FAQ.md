# nanoMODBUS on the LP-MSPM0G3507: questions and fixes

Errors and questions for the Modbus RTU server in [README.md](README.md), run on an LP-MSPM0G3507 on 2026-11-14. Terms: [docs/vocab.md](../../docs/vocab.md). Board-wide errors are in [mspm0g3507/FAQ.md](../../mspm0g3507/FAQ.md).

### Does nanoMODBUS run on the LP-MSPM0G3507?

Yes, with the library unchanged. v1.23.0 as a server over the probe's USB serial port passed 22 of 22 checks with pymodbus 3.16.2, using 9.1 kB of flash. You supply a UART glue file and a register map; both are in `app/`. The image suits a bench cable, not a shared bus (see the README's "Before it goes on a shared bus").

### The link ends `undefined symbol: interruptVectors`

Compile the SDK's `startup_mspm0g350x_ticlang.c` with the program. SysConfig's output does not include the startup file, and the first build here left it out. `build.sh` now compiles it from the SDK folder.

### The board never answers, and the program is stuck in the temperature read

Keep the ADC's repeat mode on in SysConfig, start the conversion, wait for the result flag, then stop the conversion. With repeat mode off, SysConfig leaves out `DL_ADC12_initSingleSample` and the conversion never finishes. TI's example does it the working way: `examples/nortos/LP_MSPM0G3507/driverlib/adc12_internal_temp_sensor_mathacl` in SDK 2.11.00.07. The stuck program was seen in the debugger on the first image on the board.

### pymodbus raises `unexpected keyword argument 'slave'`

Pass `device_id=1` instead of `slave=1`. `modbus_test.py` uses `device_id` and ran on pymodbus 3.16.2. The version where the name changed is not recorded in this repo, so on an older pymodbus the opposite error may appear.

### The test passes but I think a failed request was hidden

pymodbus retries each request 3 times by default, so a lost reply can look like a slow one. Create the client with `retries=0` to count every failure; the 0 of 3000 errors in the results table were counted that way.

### No reply right after `frl flash` or `frl verify-image`

Reset the chip with `reset run` in OpenOCD, or unplug and replug USB. The debugger can leave the chip stopped. This was observed once after `verify-image`, with no reply until a `reset run`; it is not saved in a log. Use the probe's port ending in 1, not the one ending in 4; the port ending in 4 gave no reply (also observed, not saved).

### The uptime register starts again from 0

Read uptime only with no debugger attached. OpenOCD connections restarted the program (observed, not saved in a log), so the uptime counter restarted each time.

### `FRL-E032 FAILED: programming did not verify` after flashing

Run `frl verify-image` on the same image. OpenOCD said `error executing cortex_m crc algorithm` on each write here, and `verify-image` said the flash holds exactly the image, so the write was good. The same pattern, and the fix in `frl`, are in [mspm0g3507/FAQ.md](../../mspm0g3507/FAQ.md) and `docs/frl-errors.md#frl-e032`.

### A long function 16 request overruns the frame buffer. Is this fixed?

No; neither fix was applied or tested here. In nanoMODBUS v1.23.0, `handle_write_multiple_registers` reads the declared data bytes before it checks the 246-byte limit, so a request declaring 255 bytes overruns the 260-byte frame buffer by 2 bytes. Function 21 (Write File Record) has a similar late check and is turned off in `build.sh`. Details and the one-line fix are in the README's "Before it goes on a shared bus". Read from `nanomodbus.c`; the overrun was not run on the board.
