# CherryUSB on the LP-MSPM0G5187: glue file, device and size detail

Detail moved out of the [README](README.md). 1 kB = 1,024 bytes; byte counts are in size. Terms: [docs/vocab.md](../../docs/vocab.md).

## The glue file

`port/musb/usb_glue_mspm0.c` provides what `usb_dc_musb.c` asks of a glue file:

| What the driver asks for | MSPM0G518x answer |
|---|---|
| Register base | `USBFS0_BASE + 0x2000`: the MUSB block follows 0x2000 bytes of wrapper |
| Interrupt | One NVIC (interrupt controller) line, `USBFS0_INT_IRQn`. The handler reads the wrapper's `IIDX` (the pending-interrupt index; reading it clears the wrapper flag), then calls `USBD_IRQHandler(0)`. `IMASK` enables the wrapper's three sources (general, TX endpoints, RX endpoints) |
| Clock and power | `GPRCM.RSTCTL` reset, `GPRCM.PWREN` on, wait for the `USBFS0READY` status, `USBMODE` set to device with the on-chip PHY (routes PA26 DM and PA27 DP). The 80 MHz CPU clock and the USB frequency-locked loop on start-of-frame come from SysConfig (`board/cherryusb_g5187.syscfg`) |
| FIFO table | Endpoint 0 at 64 bytes, endpoints 1 to 7 each with a separate 64-byte TX and RX FIFO (a FIFO is the endpoint's packet buffer): 960 bytes in all |
| Delay | `DL_Common_delayCycles` at 80 MHz (used only by remote wake-up, not exercised) |

`usb_glue_ti.c` gives each endpoint one shared FIFO; this glue uses separate TX and RX FIFOs. The shared layout was not tested.

## The device

`board/app_main.c`. Vendor id 0xCAFE (the id TinyUSB's examples use; not allocated to this lab), product id 0x4CB1, and the chip's 32-bit trace id as the USB serial string.

- CDC ACM: bulk IN 0x81, bulk OUT 0x02, interrupt IN 0x83. The OUT callback copies each packet into a 2 kB ring; the main loop starts IN transfers of up to 64 bytes from the ring. The ring gives the echo flow control: the host's writes block instead of dropping bytes.
- HID: vendor usage page 0xFF00 (macOS does not treat it as a keyboard), interrupt IN 0x84, 8-byte input report every 10 ms. Bytes 0 and 1 are a sequence number, bytes 2 and 3 are `C4 B1`, bytes 4 to 6 are the low sequence byte XOR `5A` and the next two values, byte 7 is the XOR of bytes 0 to 6.
- A reset-line pulse restarts the chip and the stack re-enumerates.

## Size by object

From the map in size: of the 9.6 kB of code the map lists per object, `usbd_core.o` is 4.0 kB, `usb_dc_musb.o` 2.1 kB, the application 1.3 kB, SysConfig's generated clock code 1.0 kB, the CDC class 0.6 kB (606 B), the HID class 0.2 kB (230 B) and the glue 130 B. The TinyUSB rows in the README come from the other port's log, copied into `logs/size.txt`.

## Speed checks

- Two fit passes (fit-repeat) gave 559.5 kB/s with 0.2 and 0.3 ms fixed cost per block; the third pass (fit) gave 544.4 kB/s with a fitted fixed cost of -0.8 ms. The third is not explained; suspected: a host-side stall (128 kB and 256 kB blocks took 0.2445 s and 0.4801 s against 0.2291 s and 0.4574 s; not checked).
- 512-byte transfers: run medians 553.0, 553.5 and 553.2 kB/s (logs); the HID interval mean in run 2 was 9.97 ms.
- Full-speed limit, computed: 19 packets of 64 bytes per 1 ms frame is 1,187.5 kB/s; the limit is shared by both directions, and 558 kB/s each way is 1,116 kB/s together, 94 percent of it.
