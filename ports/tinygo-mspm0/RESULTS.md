# tinygo-mspm0: build sizes and generator inputs

Terms: [vocab](../../docs/vocab.md). 1 kB = 1,024 bytes. Sizes from `logs/size.txt`, TinyGo 0.45.0, 2026-12-14.

## Against STM32 Cortex-M0+ targets, build size only

The same `proof.go` and `hello.go`, built by TinyGo 0.45.0 for STM32 boards. No board, so no speed.

| Target | Proof flash and RAM | Hello flash and RAM |
|---|---|---|
| `lp-mspm0g3519` (this port) | 10.2 kB and 4.2 kB | 5.3 kB and 4.1 kB |
| `nucleo-g0b1re` (STM32G0B1RE, 64 MHz) | 13.2 kB and 5.5 kB | 8.3 kB and 5.4 kB |
| `nucleo-l031k6` (STM32L031K6, 32 kB flash, 8 kB RAM) | 12.7 kB and 3.1 kB | not built |

The `machine` package is 1.9 kB of flash in the L031K6 build and 188 B here (`logs/size.txt`). This port links no peripheral beyond the console and the LED pin, so a port with more drivers will be larger.


## Hello image

The hello program (println, Sleep, LED) builds to 5.3 kB flash and 4.1 kB RAM. It was built, never flashed.

## Generated files

The device package is generated because TI publishes no SVD (the register description file TinyGo's device packages come from); the SDK has C headers only. `tools/gen_device.py` reads base addresses and the 32 interrupt lines from `mspm0g351x.h`, register offsets from `hw_gpio.h`, `hw_uart.h` and `hw_iomux.h`, the vector order from `startup_mspm0g351x_ticlang.c`, and the IOMUX pin-control number of each PA, PB and PC pin from SysConfig's `MSPM0G351X.json`. Only GPIO, UART and IOMUX are described; other blocks are absent.


The 279-line device package, the 109-line vector table and the 201-line pin table are generated: 94 pins from SysConfig's JSON, 32 interrupt lines.
