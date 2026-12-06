"""Serial protocol to the LP-AM13E230 image (board/main.cc). One process holds the port."""
import serial, struct, time

class Dev:
    def __init__(self, port, baud=2000000):
        self.s = serial.Serial(port, baud, timeout=15); self.s.reset_input_buffer()
    def _txn(self, cmd, payload=b""):
        ck = (cmd + (len(payload) & 255) + (len(payload) >> 8) + sum(payload)) & 0xFFFF
        self.s.write(bytes([0xA5, cmd]) + struct.pack("<H", len(payload)) + payload + struct.pack("<H", ck))
        h = self._read(4)
        if h[0] != 0x5A: raise IOError("bad reply start %r" % h)
        st, n = h[1], h[2] | h[3] << 8
        body = self._read(n); rk = struct.unpack("<H", self._read(2))[0]
        if rk != (st + (n & 255) + (n >> 8) + sum(body)) & 0xFFFF: raise IOError("reply checksum")
        return st, body
    def _read(self, n):
        b = self.s.read(n)
        if len(b) != n: raise IOError("timeout: got %d of %d" % (len(b), n))
        return b
    def info(self):
        st, b = self._txn(ord("I"))
        assert st == 0
        mid, ready, inb, outb, used, tot = struct.unpack_from("<BBHHII", b, 0)
        isc, izp, osc, ozp = struct.unpack_from("<fifi", b, 14)
        cmsis, = struct.unpack_from("<B", b, 30); mlen, = struct.unpack_from("<I", b, 31)
        return dict(model_id=mid, ready=ready, in_bytes=inb, out_bytes=outb, arena_used=used, arena_bytes=tot,
                    in_scale=isc, in_zp=izp, out_scale=osc, out_zp=ozp, cmsis=cmsis & 1, sram3_sbus_test_ok=bool(cmsis & 2), model_bytes=mlen)
    def cycles(self):
        st, b = self._txn(ord("C")); return struct.unpack("<I", b)[0]
    def run(self, x):
        """x: bytes of the int8 input. Returns (output int8 array bytes, cycles)."""
        st, b = self._txn(ord("R"), bytes(x))
        if st: raise IOError("device status %d" % st)
        return b[4:], struct.unpack("<I", b[:4])[0]
