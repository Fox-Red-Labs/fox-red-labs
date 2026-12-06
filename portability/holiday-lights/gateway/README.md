# Lights gateway

`lights_gateway.c` runs on an LP-CC1354P10-1 on USB beside the hub. It prints every packet it hears as a `pkt` line on its serial port and sends a `cmd <hex>` line as one radio packet at once. It holds no key: the hub signs every command and checks every packet. The contract is `../link/PROTOCOL.md`; the program that talks to it is `../hub/lights_hub.py`.

It is TI's `rfPacketRx` example (SimpleLink F2 SDK 8.33.00.16) with one source file replaced, the frequency set to 915 MHz and a serial port added. `build.sh` copies the example from your SDK, so nothing of TI's is kept in this folder.

## Build

```text
bash portability/holiday-lights/gateway/build.sh
```

You should see `built .../out/cc1354p10/holiday-lights-gateway/lights_gateway.out and lights_gateway_main.bin (31972 bytes of main flash)` and a size table: 31.3 kB of code, built 2026-12-04 with TI Arm Clang 5.1.1.LTS and SysConfig 1.28.0 on an Apple silicon Mac. The script never flashes.

- The SDK is found in TI's install folders. Anywhere else: `FRL_F2_SDK=<the SDK folder>`. It needs its built libraries: TI's installer has them; for the copy on GitHub, `cc1354p10/radio-rx/README.md` has the steps, and `F2_EXAMPLE=<the rfPacketRx folder>` points at the example, which GitHub keeps in a separate repository.
- `GW_TX_DBM=<level>` changes the transmit level (default 10).

## Write it to the board

Writing replaces the program the board holds. Back the board up first (`python3 tools/frl/frl.py backup --board cc1354p10 --probe <serial>`).

What ran, 2026-12-04, on the gateway board in the house: TI's DSLite wrote `lights_gateway_main.bin` to main flash from address 0 and verified it, and `xds110reset` started it. The board keeps its own boot configuration (the CCFG), because the file leaves it out. `<ccxml>` is a target file for your probe: copy `cc1354p10/CC1354P10.ccxml` and put your probe's serial in it.

```text
DSLite flash -c <ccxml> -e -f -v out/cc1354p10/holiday-lights-gateway/lights_gateway_main.bin,0x0
xds110reset -s <probe serial>
```

`python3 tools/frl/toolpath.py dslite` prints where DSLite is; `xds110reset` is in CCStudio's `ccs_base/common/uscif/xds110/`. A DSLite write does not start the program on this board: without the reset the serial port stays silent.

## Check it

Open the board's first serial port at 115200. After the reset it prints:

```text
lights gateway: CC1354P10 listening at 915 MHz, 50 kbps 2-GFSK, sync 0x930B51DE
```

Then a `count` and a `link` line about every 14 s, and a `pkt` line for every packet heard. Type `cmd zz` and it answers `tx bad`. A line the hub writes gets `tx sent len=N ok=1`.

| Checked on the board, 2026-12-04 | Result |
|---|---|
| The banner after the reset | printed |
| `cmd zz`, a packet that does not start `H` 2, a 55-byte packet | `tx bad` each |
| A 15-byte and a 54-byte command packet | `tx sent len=15 ok=1`, `tx sent len=54 ok=1` |
| `count` and `link` lines | every 14 s |
| A packet from the box | heard on 2026-12-05: the hub put the saved look back when the box powered up, and Home Assistant commands sent through this gateway were confirmed by the box. The `pkt` lines themselves were not saved |

## Radio

One fixed channel at 915 MHz, 50 kbps 2-GFSK, 25 kHz deviation, sync word 0x930B51DE, as `../link/PROTOCOL.md` says. Transmit level 10 dBm (`GW_TX_DBM`). 915 MHz is the band of the Americas: check your region's band and power limit.

The gateway is deaf while it transmits, about 10 ms for the longest packet. The box sends each event three times and the hub repeats a command that is not confirmed, which covers it.
