# micro-ROS (ROS 2 Jazzy) on the LP-AM13E230

A bare-metal micro-ROS node (rclc, Micro XRCE-DDS client, custom serial transport at 921,600 baud) runs on the LP-AM13E230 development kit's AM13E23019 and talks to a ROS 2 Jazzy graph through a micro-ROS agent. It publishes a 10 Hz counter and a temperature message, echoes a topic and answers one service. The image is 88.1 kB of flash and 39.0 kB of RAM. The host proof passed 9 of 9 checks in each of 3 runs.

| What | Number | Conditions | Source |
|---|---|---|---|
| Host checks passed | 9 of 9, 3 of 3 runs | `host/proof.py` in the agent container, rclpy | `logs/run1.txt` to `run3.txt` |
| Counter (std_msgs/Int32, 10 Hz) | 600 messages per 60 s run, 0 gaps or repeats; 10.001, 10.000, 9.998 Hz | reliable QoS; 600 messages resolve 0.17 percent, so no finer clock claim | `logs/run1.txt` to `run3.txt` |
| Echo round trip | 300 of 300 returned; median 57.0, 58.1 and 51.0 ms; minimum 26.5 to 27.2 ms; p95 118 to 121 ms; maximum 152 to 168 ms | 100 one-at-a-time Int32 echoes per run, timed in rclpy in the agent container | `logs/run1.txt` to `run3.txt` |
| Service | 30 of 30 `example_interfaces/AddTwoInts` calls right | 10 per run, including sums above 2^31 | `logs/run1.txt` to `run3.txt` |
| Reset to agent session | board counter 779 to 837 ms (median 818); 0.94 to 0.98 s until the host sees the first counter message | 9 resets by a message on `am13/reset`; agent already running; the board's number is SysTick ms at "executor ready" | `logs/run1.txt` to `run3.txt` |
| Flash | 90,224 bytes (88.1 kB), 17.2 percent of 512 kB | `-Os`; 73.8 kB of code, 7.0 kB read-only data, 7.0 kB initialised data | `logs/size.txt` |
| RAM | 39,932 bytes (39.0 kB) of 96 kB RAM_S | static 28.3 kB (`.data`, `.bss`, vector copy) + heap high-water 2.7 kB + 8 kB stack reserved; stack use itself not measured | `logs/size.txt`, `logs/ram-readback.txt` |
| Restore | main flash and NONMAIN sha256 equal to the backup | `restore_dslite.sh`, read back with DSLite | `logs/restore.txt` |

Terms: [vocab](../../docs/vocab.md). **micro-ROS** is ROS 2 for microcontrollers: a client library on the chip and an **agent** program on a computer that joins it to the ROS 2 network. **XRCE-DDS** is the protocol between the two, **rclc** the C client API. **QoS** (quality of service) is a topic's delivery setting; reliable resends lost messages. **colcon** is the ROS 2 build tool. **newlib** is the GCC toolchain's C library. **socat** joins a TCP connection to a serial-style device. A **pty** is a virtual serial device. **Jazzy** is the ROS 2 release used. **rclpy** is the ROS 2 Python client library. **SysTick** is the Arm core's timer, **DSLite** the flasher in UniFlash, **NONMAIN** the chip's boot configuration area. 1 kB = 1,024 bytes. Checked on macOS with micro-ROS Jazzy (Docker images `microros/micro_ros_static_library_builder:jazzy`, `microros/micro-ros-agent:jazzy`), arm-none-eabi-gcc 14.3.1 for the image and 13.2.1 for the library (`logs/size.txt`), AM13E2x SDK 26.01.00.03. SysConfig 1.28.0 and UniFlash 9.6.0 were read from the installed tools after the runs (`logs/tool-versions.txt`).

## The line

`EXPECTATION.txt`, written before the first measurement, records no TI support found in micro-ROS's platform folders, its STM32 helper or a GitHub search for TI parts. This port is generic Cortex-M33: the STM32 helper's library recipe with four settings changed, linked with a 163-line board file (`board/main.c`) holding a UART receive interrupt into a ring buffer, a polled transmit, a 1 kHz SysTick and a `clock_gettime`. No RTOS is needed: its allocators use newlib `malloc`.

Differences from stock:
- The stock `colcon.meta` writes `-UCLIENT_PROFILE_STREAM_FRAMING=ON`, an undefine flag. This port's copy writes `-D`. The image ran with `-D`; the stock flag was not run, so what it would do is not known (`logs/colcon-meta.diff`).
- `build.sh` links `libutils_nortos` beside the other SDK GCC libraries.
- `board/microros.ld` is the SDK's GCC linker file with one flash region of 512 kB instead of two 256 kB banks.

TI Arm Clang was not tried: the library is built by colcon with GCC and newlib, so the image is linked with the same GCC to keep one libc.

## What the node does

- `am13/counter` (std_msgs/Int32): 10 Hz from a 100 ms timer, counts from 0 at each start.
- `am13/temp` (sensor_msgs/Temperature): 1 Hz; the value is synthetic (25.0 + 0.1 * (counter mod 50) degrees C), no sensor is read.
- `am13/boot_ms` (Int32): 1 Hz, SysTick milliseconds until ready.
- `am13/echo_in` to `am13/echo_out` (Int32): republishes at once. `am13/reset` (Int32): any message restarts the chip.
- `am13/add_two_ints` (example_interfaces/AddTwoInts): 64-bit sum.

The client key is fixed (0xA13E2300), so a restarted chip replaces its old session (`session re-established` in `logs/agent.log`). The firmware also resets itself after 5 failed publishes in a row (`board/main.c`); no kept log exercises that path.

## Steps

Run these from `ports/microros-am13`. `<probe serial>` is your probe's serial number (`python3 ../../tools/frl/frl.py detect`). Install the free TI tools as in [../nanomodbus-am13/README.md](../nanomodbus-am13/README.md), an arm-none-eabi GCC (set `GCCBIN`) and Docker.

1. Build the library (needs the network): `bash host/build_lib.sh`, or `bash host/build_lib.sh <ssh host>` to build on another machine's Docker. You should get `out/lib/libmicroros/libmicroros.a`, 11.9 MB (`logs/size.txt`).
2. Build the image: `bash build.sh`, then `cp out/microros.elf out/microros.out`. You should see the size line from `logs/size.txt`:
   ```
      text	   data	    bss	    dec	    hex	filename
     83032	   7192	  21768	 111992	  1b578	out/microros.elf
   ```
3. Back up the board: `python3 ../../tools/frl/frl.py backup --board am13e230 --probe <probe serial>`. Then run `python3 ../../tools/preflight_image.py am13e230 out/microros.out --map out/microros.map` Its last line is the verdict: `SAFE: no check fired (this is not proof; the checks are heuristic)`, or a line that starts `WARN:`, `REFUSE:` or `NOT CHECKED:` (the texts are in `tools/preflight_image.py`). Do not flash on `REFUSE`. The output of this run was not kept.
4. Flash: `bash flash.sh out/microros.out <probe serial>`. The flash output of this run was not kept; step 5 shows whether the image runs.
5. Prove it: `bash host/run3.sh <probe serial> logs-mine`. It starts `host/serial_bridge.py` (needs pyserial) and the agent container, runs `host/proof.py` three times and stops both. Each run ends like `logs/run3.txt`:
   ```
   PASS service: 10 of 10 calls returned the right sum (64-bit sums, including values above 2^31)
   RESULT PASS
   ```
6. Put the board back: `bash restore_dslite.sh <backup folder> <probe serial>`. You should see, as in `logs/restore.txt`:
   ```
   main flash: backup 5bfea71f... read-back 5bfea71f... MATCH
   NONMAIN:    backup 7cb48c5e... read-back 7cb48c5e... MATCH
   ```

Docker on a Mac cannot open a serial device, so `serial_bridge.py` serves the port on TCP port 9921 (all interfaces while it runs) and `socat` in the container turns it into a pty for the agent. On Linux, run the agent with `--dev /dev/ttyACM0` and skip the bridge.

## Changes to upstream

`host/library_generation/colcon.meta` and `host/lib_gen_in_container.sh` are changed copies of `colcon.meta` and `library_generation.sh` from [micro_ros_stm32cubemx_utils](https://github.com/micro-ROS/micro_ros_stm32cubemx_utils) (jazzy, commit a5b2127495ae, Apache-2.0, license text in `third-party/micro-ros-stm32cubemx-utils/LICENSE`). The script carries the notice in its first lines; JSON has no comments, so the notice for `colcon.meta` is `host/library_generation/colcon.meta.NOTICE`.

- `colcon.meta`: the `-D` fix above; `RMW_UXRCE_MAX_PUBLISHERS` 10 to 4, `RMW_UXRCE_MAX_SUBSCRIPTIONS` 5 to 2, `RMW_UXRCE_MAX_SERVICES` 1 to 2 (`logs/colcon-meta.diff`).
- `lib_gen_in_container.sh`: no CFLAGS prompt; CFLAGS `-mcpu=cortex-m33 -mthumb -mfpu=fpv5-sp-d16 -mfloat-abi=hard -Os -ffunction-sections -fdata-sections`. It builds the Jazzy branches as of the build day.

## Not tried

FreeRTOS, best-effort QoS, parameters, actions, a service caller on the chip, a real temperature reading, UDP or USB transports, other baud rates, soak runs, stack use, and where the 27 ms echo floor and the tail up to 168 ms come from.

## If you see this

- The agent logs a session but no topics appear: wait for `host/run_agent.sh` to finish installing `socat` and `ros-jazzy-example-interfaces` in the container.
