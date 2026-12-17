#!/usr/bin/env python3
"""Host for the F2800137 SCI flash kernel (C2000Ware example flash_kernel_ex3_sci_flash_kernel). pyserial only; runs on macOS and Linux.

  python3 -I host/fkhost.py <port> update <app boot table .txt> [--baud 115200] [--corrupt-chunk N] [--no-run] [--log FILE]
  python3 -I host/fkhost.py <port> erase  <app boot table .txt>
  python3 -I host/fkhost.py <port> verify <app boot table .txt>
  python3 -I host/fkhost.py <port> run    <entry address, e.g. 0x80000>
  python3 -I host/fkhost.py info <app boot table .txt>

The boot table is what TI's hex tool writes with:  hex2000 app.out -boot -sci8 --boot_align_sect -a -o app.txt
Protocol, read from the kernel source (flash_kernel_ex3_sci_get_function.c, _boot.c, _erase.c, _verify.c); every word travels low byte first:
  autobaud    host sends 0x41; the kernel measures the bit time and echoes 0x41.
  command     host -> kernel packet:  0x1BE4, length in bytes of the data, command, data words, checksum, 0xE41B.
              checksum = sum of the bytes of command and data, 16 bits. The kernel answers 0x2D (ACK) or 0xA5 (NAK).
  reply       kernel -> host packet:  0x1BE4, 12, command, status, address (2 words), flash API error, FSM status (2 words), checksum, 0xE41B.
              The kernel waits for a 0x2D from the host after EVERY byte it sends, and for one more 0x2D after the last byte.
  erase       0x0300, data = sectors 0..31 as a 32-bit mask (low word first), then one word whose bit n erases the 8-sector group 32+8n..39+8n.
  program     0x0100, then the boot table is streamed with no packet around it: key 0x08AA, 8 reserved words, entry address (32 bits, high word first),
              then blocks (size in words, 32-bit address, data), ended by a size of 0. The kernel sends a running 16-bit byte-sum
              (2 bytes, each ACKed by the host) after the header and after every chunk of up to 128 words; the host sends the next chunk after it.
  verify      0x0500, the same stream; the kernel compares it with the flash and reports the first mismatch address in the reply.
  run         0x000E, data = entry address (low word, high word); the kernel jumps there and sends no reply.
"""
import argparse, re, struct, sys, time
FLASH_BASE, SECTOR_WORDS, N_SECTORS = 0x80000, 0x400, 128
ACK, NAK = 0x2D, 0xA5
CMD = {"program": 0x0100, "erase": 0x0300, "verify": 0x0500, "run": 0x000E}
STATUS = {0x1000: "NO_ERROR", 0x2000: "BLANK_ERROR", 0x3000: "VERIFY_ERROR", 0x4000: "PROGRAM_ERROR", 0x5000: "COMMAND_ERROR",
          0x6000: "UNLOCK_ERROR", 0x2100: "BANK_ERASE_ERROR", 0x2200: "CLEAR_MORE_ERROR", 0x2300: "CLEAR_STATUS_ERROR"}
CHUNK_WORDS = 128


class ProtocolError(Exception):
    pass


class ChecksumError(ProtocolError):
    pass


def parse_boot_table(path):
    """Boot table text (hex2000 -boot -sci8 -a) -> dict(raw bytes, entry, blocks=[(addr, nwords, offset_of_data)])."""
    t = open(path, "rb").read()
    raw = bytes(int(x, 16) for x in re.findall(rb"[0-9A-Fa-f]{2}", t))
    if raw[:2] != b"\xAA\x08":
        raise ProtocolError("not an SCI8 boot table: key 0x08AA missing")
    entry = (raw[18] | raw[19] << 8) << 16 | (raw[20] | raw[21] << 8)
    p, blocks = 22, []
    while True:
        n = raw[p] | raw[p + 1] << 8
        p += 2
        if n == 0:
            break
        a = (raw[p] | raw[p + 1] << 8) << 16 | (raw[p + 2] | raw[p + 3] << 8)
        p += 4
        blocks.append((a, n, p))
        p += 2 * n
    if p != len(raw):
        raise ProtocolError("boot table has %d bytes after the end marker" % (len(raw) - p))
    return {"raw": raw, "entry": entry, "blocks": blocks}


def sectors_of(bt):
    """Sector numbers (0..127) the image touches."""
    s = set()
    for a, n, _ in bt["blocks"]:
        if a < FLASH_BASE or a + n > FLASH_BASE + N_SECTORS * SECTOR_WORDS:
            raise ProtocolError("block at 0x%X is outside main flash" % a)
        if a % 8:
            raise ProtocolError("block at 0x%X is not 8-word aligned (the kernel programs 8 words at a time)" % a)
        first = (a - FLASH_BASE) // SECTOR_WORDS
        last = (a + n - 1 - FLASH_BASE) // SECTOR_WORDS
        s.update(range(first, last + 1))
    return sorted(s)


def erase_masks(sectors):
    """The kernel erases sectors 0..31 one by one and sectors 32..127 in groups of 8."""
    low = 0
    grp = 0
    for s in sectors:
        if s < 32:
            low |= 1 << s
        else:
            grp |= 1 << ((s - 32) // 8)
    erased = set(s for s in range(32) if low >> s & 1)
    for g in range(12):
        if grp >> g & 1:
            erased.update(range(32 + 8 * g, 40 + 8 * g))
    return low, grp, sorted(erased)


def expected_flash(before, bt, erased):
    """Model of the flash after the update: `before` (bytes, 2 per word) with the erased sectors set to 0xFF and the image words written."""
    img = bytearray(before)
    for s in erased:
        o = s * SECTOR_WORDS * 2
        img[o:o + SECTOR_WORDS * 2] = b"\xff" * (SECTOR_WORDS * 2)
    for a, n, off in bt["blocks"]:
        o = (a - FLASH_BASE) * 2
        img[o:o + 2 * n] = bt["raw"][off:off + 2 * n]
    return bytes(img)


class Kernel:
    def __init__(self, port, baud=115200, log=print):
        import serial
        self.s = serial.Serial(port, baud, timeout=2)
        self.log = log
        self.t = {}

    def close(self):
        self.s.close()

    def rd(self, n, timeout=None):
        if timeout:
            self.s.timeout = timeout
        d = self.s.read(n)
        if len(d) != n:
            raise ProtocolError("timeout: wanted %d bytes, got %d (%s)" % (n, len(d), d.hex()))
        return d

    def autobaud(self, tries=12):
        for i in range(tries):
            self.s.reset_input_buffer()
            self.s.write(b"A")
            d = self.s.read(1)
            if d == b"A":
                self.log("autobaud locked on try %d" % (i + 1))
                return
            time.sleep(0.3)
        raise ProtocolError("no autobaud echo after %d tries: is the kernel running (host/kernel_load.js) and is the port the probe's?" % tries)

    def send_packet(self, cmd, words=()):
        data = b"".join(struct.pack("<H", w & 0xFFFF) for w in words)
        body = struct.pack("<H", cmd) + data
        ck = sum(body) & 0xFFFF
        self.s.write(struct.pack("<HH", 0x1BE4, len(data)) + body + struct.pack("<HH", ck, 0xE41B))
        a = self.rd(1, 3)[0]
        if a != ACK:
            raise ProtocolError("kernel answered %#x to command %#06x (0xA5 = NAK: start, checksum or end marker wrong)" % (a, cmd))

    def recv_reply(self, cmd, timeout=30):
        """Read the 22-byte reply, ACKing each byte, then the packet ACK."""
        got = bytearray()
        self.s.timeout = timeout
        for _ in range(22):
            b = self.rd(1, timeout)
            got += b
            self.s.write(bytes([ACK]))
        self.s.write(bytes([ACK]))
        w = struct.unpack("<HHHHHHHHHHH", bytes(got))
        start, length, c, status, a_lo, a_hi, apierr, f_lo, f_hi, ck, end = w
        if start != 0x1BE4 or end != 0xE41B or length != 12:
            raise ProtocolError("malformed reply %s" % bytes(got).hex())
        if (sum(bytes(got)[4:18]) & 0xFFFF) != ck:
            raise ProtocolError("reply checksum wrong")
        if c != cmd:
            raise ProtocolError("reply is for command %#x, expected %#x" % (c, cmd))
        return {"status": status, "status_name": STATUS.get(status, "?"), "address": a_hi << 16 | a_lo, "flash_api_error": apierr,
                "fsm_status": f_hi << 16 | f_lo}

    def read_checksum(self, expect, what):
        lo = self.rd(1, 30)
        self.s.write(bytes([ACK]))
        hi = self.rd(1, 5)
        self.s.write(bytes([ACK]))
        got = lo[0] | hi[0] << 8
        if got != (expect & 0xFFFF):
            raise ChecksumError("checksum mismatch after %s: kernel %#06x, host %#06x" % (what, got, expect & 0xFFFF))

    def stream(self, bt, cmd, corrupt_chunk=None):
        """Send command `cmd` (program or verify) and stream the boot table with the kernel's per-chunk checksums."""
        raw = bt["raw"]
        self.send_packet(cmd)
        run = 0
        self.s.write(raw[:22])
        run += sum(raw[:22])
        self.read_checksum(run, "the header")
        chunk_no = 0
        for a, n, off in bt["blocks"]:
            hdr = raw[off - 6:off]            # size word, 32-bit address
            self.s.write(hdr)
            run += sum(hdr)
            done = 0
            while done < n:
                w = min(CHUNK_WORDS, n - done)
                data = bytearray(raw[off + 2 * done:off + 2 * (done + w)])
                run += sum(data)               # the host's sum is of what it MEANS to send
                if corrupt_chunk is not None and chunk_no == corrupt_chunk:
                    data[len(data) // 2] ^= 0x01
                    self.log("corrupting one bit in chunk %d (block 0x%X, word %d of the chunk)" % (chunk_no, a, len(data) // 4))
                self.s.write(bytes(data))
                self.read_checksum(run, "chunk %d (block 0x%X)" % (chunk_no, a))
                done += w
                chunk_no += 1
        self.s.write(b"\x00\x00")              # end marker
        return chunk_no

    def timed(self, name, fn):
        t0 = time.monotonic()
        r = fn()
        self.t[name] = time.monotonic() - t0
        return r

    def erase(self, bt):
        low, grp, erased = erase_masks(sectors_of(bt))
        self.log("erase: sectors %s" % erased)
        self.send_packet(CMD["erase"], [low & 0xFFFF, low >> 16, grp])
        r = self.recv_reply(CMD["erase"], timeout=60)
        self.log("erase reply: %s" % r)
        if r["status"] != 0x1000:
            raise ProtocolError("erase failed: %s" % r)
        return r, erased

    def program(self, bt, corrupt_chunk=None):
        n = self.stream(bt, CMD["program"], corrupt_chunk)
        r = self.recv_reply(CMD["program"], timeout=60)
        self.log("program reply (%d chunks): %s" % (n, r))
        if r["status"] != 0x1000:
            raise ProtocolError("program failed: %s" % r)
        return r

    def verify(self, bt):
        self.stream(bt, CMD["verify"])
        r = self.recv_reply(CMD["verify"], timeout=60)
        self.log("verify reply: %s" % r)
        return r

    def run(self, entry):
        self.send_packet(CMD["run"], [entry & 0xFFFF, entry >> 16])
        self.log("run: kernel acknowledged, jumping to %#x" % entry)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("port_or_info")
    ap.add_argument("cmd", nargs="?")
    ap.add_argument("arg", nargs="?")
    ap.add_argument("--baud", type=int, default=115200)
    ap.add_argument("--corrupt-chunk", type=int)
    ap.add_argument("--no-run", action="store_true")
    ap.add_argument("--no-erase", action="store_true", help="skip the separate erase command (the kernel still erases each sector before its first write)")
    ap.add_argument("--log")
    a = ap.parse_args()
    logf = open(a.log, "a") if a.log else None
    t_start = time.monotonic()

    def log(m):
        line = "%7.2f %s" % (time.monotonic() - t_start, m)
        print(line, flush=True)
        if logf:
            logf.write(line + "\n"); logf.flush()

    if a.port_or_info == "info":
        bt = parse_boot_table(a.cmd)
        low, grp, er = erase_masks(sectors_of(bt))
        print("entry %#x, %d blocks, %d bytes in the table" % (bt["entry"], len(bt["blocks"]), len(bt["raw"])))
        for b in bt["blocks"]:
            print("  block at %#x, %d words" % (b[0], b[1]))
        print("sectors touched %s; erase mask %#x %#x; erased %s" % (sectors_of(bt), low, grp, er))
        return 0
    k = Kernel(a.port_or_info, a.baud, log)
    rc = 0
    try:
        if a.cmd == "run":
            k.autobaud(); k.run(int(a.arg, 0)); return 0
        bt = parse_boot_table(a.arg)
        k.autobaud()
        if a.cmd == "erase":
            k.timed("erase", lambda: k.erase(bt))
        elif a.cmd == "verify":
            r = k.timed("verify", lambda: k.verify(bt))
            rc = 0 if r["status"] == 0x1000 else 4
            log("VERIFY %s%s" % (r["status_name"], "" if rc == 0 else " at address %#x" % r["address"]))
        elif a.cmd == "update":
            if not a.no_erase:
                k.timed("erase", lambda: k.erase(bt))
            k.timed("program", lambda: k.program(bt, a.corrupt_chunk))
            r = k.timed("verify", lambda: k.verify(bt))
            if r["status"] != 0x1000:
                log("VERIFY %s at address %#x" % (r["status_name"], r["address"])); rc = 4
            else:
                log("VERIFY NO_ERROR")
            if rc == 0 and not a.no_run:
                k.run(bt["entry"])
        else:
            ap.error("unknown command")
    except ChecksumError as e:
        log("DETECTED: %s" % e); rc = 3
    except ProtocolError as e:
        log("ERROR: %s" % e); rc = 5 if "no autobaud" in str(e) else 2
    finally:
        k.close()
    for n, v in k.t.items():
        log("TIME %s %.3f s" % (n, v))
    return rc


if __name__ == "__main__":
    sys.exit(main())
