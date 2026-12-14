# TI's OAD protocol on the LP-EM-CC2340R5, as the SDK source implements it

How TI's Bluetooth over-the-air download (OAD) works on the wire, read from the SimpleLink Low Power F3 SDK 9.21.00.36 source, and where TI's guide says something different. The Mac client in [`tools/oad/oad_client.py`](../../tools/oad/oad_client.py) follows the source. The update itself, step by step: [README.md](README.md). Errors and fixes: [FAQ.md](../FAQ.md). Terms: [docs/vocab.md](../../docs/vocab.md).

## The service and the sequence

Service `F000FFC0-0451-4000-B000-000000000000`, on TI's 128-bit base `F000xxxx-0451-4000-B000-000000000000`:

| Characteristic | UUID (short) | Direction | Use |
|---|---|---|---|
| Image identify | 0xFFC1 | write with response; notify | the image header; 1-byte accept or refuse |
| Image block | 0xFFC2 | write | 4-byte block number, then 236 bytes of the file |
| Control | 0xFFC5 | write without response; notify | commands, replies and block requests |

The sequence the client runs: turn on notifications for 0xFFC1 and 0xFFC5; Get Software Version (`07`); Get Block Size (`01`, reply `01 F0 00` = 240); write the 32-byte image header to 0xFFC1 with its size field set to the bytes being sent; Start (`03`); answer each block request `12 <status> <block number>` with that block; on status 14 (download complete) send Enable Image (`04`); the board replies `04 00`, drops the link, resets, and MCUboot installs the image. Sources: `source/ti/ble/profiles/oad/src/oad_profile.c`, `source/ti/ble/services/oad/src/oad_service.c` and `source/ti/ble/app_util/sw_update/src/sw_update.c` in the SDK, and TI's open-source SimpleLink Connect app (`src/components/FWUpdate/FWUpdate_Modal.tsx` on github.com/TexasInstruments/simplelink-connect).

The block size is fixed at 240 in the source, and the board ignores the offset of a long write, so every block must fit in one write. The client checks the agreed packet size first and stops if a 240-byte block would not fit, with this message from [`tools/oad/oad_client.py`](../../tools/oad/oad_client.py) (the numbers in angle brackets are filled in from the connection):

`ATT MTU <mtu> carries at most <mtu - 3> bytes a write, the target wants 240. The target ignores the offset of a long write, so this would corrupt the image. Stopping.`

## Where TI's guide and the SDK source disagree

The guide is the BLE5-Stack User's Guide in the SDK (`docs/ble5stack/ble_user_guide`, OAD chapter). Where they disagree, the client follows the source. Each row is **Tool or docs**.

| Topic | Guide says | Source does |
|---|---|---|
| Block size | chosen from the agreed packet size, 20 to 244 | always 240 (`OAD_DEFAULT_BLOCK_SIZE`) |
| Where block requests arrive | notifications on 0xFFC2 | notifications on 0xFFC5; 0xFFC2 never notifies |
| Enable Image `04` | not in the command table | required after the download, or nothing installs |
| Download complete | block number 0xFFFFFFFF | the block count (1,024 here) |
| Commands before image identify | answered with AUTH_FAIL | block size, version and status answered any time; start, enable and cancel get NOT_STARTED |
| Software version reply | 5 bytes | 7 bytes: major, minor, revision (2), build (2) |
| Bytes to send | the header's image size | `ih_img_size` leaves out the header and signature, so a client must replace it; TI's app does, the guide does not say so |
| Header table | `ih_flags` is "total length", `_pad1` is 2 bytes | MCUboot flags; `_pad1` is 4 bytes |
