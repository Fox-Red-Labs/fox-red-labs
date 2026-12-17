# Every measurement, libcanard on the LP-AM13E230

All numbers from the logs named in each row. 1 kB = 1,024 bytes. Image: libcanard 5.0 unedited, TI Arm Clang 5.1.1.LTS `-Os`, AM13E2x SDK 26.01.00.03, MCAN0 in internal loopback, 200 MHz core.

| What | Number | Conditions | Source |
|---|---|---|---|
| Self-check result | 100 of 100 pass, in each of 3 resets | the check list runs twice: classic CAN with 8 octets per frame (49 checks), then CAN FD with 64 octets per frame (51 checks, two only the FD pass has) | `logs/run1.txt` to `logs/run3.txt` |
| Board output against the Mac's | 184 of 184 compared lines equal, 100 of 100 check lines equal | each of the 3 runs; the Mac runs the same `board/test_core.c` against the stock library with a software link | `logs/compare-run1.txt` to `logs/compare-run3.txt` |
| Library patch | 0 hunks | stock source, built unedited | `build.sh` (copies nothing, patches nothing) |
| Through the CAN block | 86 of 100 checks (42 of 49 classic, 44 of 51 FD); 0 frames lost; every frame came back with the same identifier, length, FD flag and BRS flag | 4,776 classic frames and 5,453 FD frames in the run, 673 FD frames with BRS set | `logs/run1.txt`, `LINKSUM` and `frames_came_back_equal_with_same_format` lines |
| 64-octet frames | 9 single-frame lengths from 8 to 63 octets sent as 12 to 64 octet frames with the right DLC (9 to 15); an FD node and a classic node on one bus | CAN FD pass | `logs/run1.txt`, `fd_single_frame_padding_and_dlc`, `fd_bus_with_a_classic_sender` |
| Bit-rate switching | one 64-octet FD frame takes 197.5 us with BRS (39,510 cycles) and 622.0 us without (124,402 to 124,408 cycles): 3.15 times faster | 20 frames each, transmit request to frame in the receive FIFO, SysTick at 200 MHz; computed from the bit count without stuff bits: 182.5 us and 595 us; the 124,402 is run 1, 124,408 runs 2 and 3 | `logs/run1.txt` to `logs/run3.txt`, `BRSTIME` lines |
| 300-octet transfer, CAN FD | 1,251 us (250,121 cycles in run 1, 250,122 in runs 2 and 3), 5 frames; min 249,978 and max 250,268 cycles in all 3 runs | mean of 100, publish to delivery in a third node, 4 Mbit/s data rate | `logs/run1.txt` to `logs/run3.txt`, `TIME fd` lines |
| 300-octet transfer, classic CAN | 7,069 us (1,413,755 cycles in run 1, 1,413,731 in runs 2 and 3), 44 frames; min 1,410,553 (run 1) or 1,410,353 (runs 2 and 3); max 1,421,353 in all 3 runs | same method, 1 Mbit/s | `logs/run1.txt` to `logs/run3.txt`, `TIME classic` lines |
| Payload rate | about 240,000 octets a second with CAN FD, 42,000 classic: 5.65 times | 300 octets divided by the two means; includes the software of three nodes | the two rows above |
| Flash | 46,664 bytes (45.6 kB), 8.9 percent of the 512 kB | before linking: `canard.o` 11,595 bytes (11.3 kB), `test_core.o` 22,143 bytes (21.6 kB, mostly check text), `main.o` 3,156 bytes (3.1 kB), SDK configuration 1,100 bytes (1.1 kB) | `logs/size.txt`, `logs/size-objects.txt` |
| RAM | 45,158 bytes (44.1 kB): 45,094 in RAM_S and 64 in RAM_C | includes the 4,096 byte stack; the three block pools of the checks are 20,992 bytes (20.5 kB) of it, from the constants in `board/test_core.c`; `test_core.o` `.bss` is 35,585 bytes (34.8 kB) in all; stack use not measured | `logs/size.txt`, `logs/size-objects.txt` |
| Per node and subscription | 224 bytes per `canard_t`, 56 bytes per `canard_subscription_t` | printed by the image (the Mac prints 336 and 88: 64-bit pointers) | `logs/run1.txt`, `logs/host-output.txt`, `INFO board` line |
| Restore | main flash and NONMAIN sha256 equal to the backup | written back with `restore_dslite.sh` (DSLite), read back before the restored firmware ran | `logs/restore.txt` |
