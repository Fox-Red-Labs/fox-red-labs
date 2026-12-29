"""Talk to an XDS110 debug probe's EnergyTrace commands over USB with libusb, with no TI driver.

Native on Apple silicon (run 2026-12-21). It uses only standard libusb calls, so Intel Macs and
Linux on x86_64 and Arm should work too; they have not been run.
Used by etcap.py; the class mirrors the calls etcap.py makes on TI's driver library, so the
capture code is the same with either backend.

Protocol, from a USB trace of CCStudio 21.0.1's libjscxds110 talking to XDS110 firmware
3.0.0.43 on 2026-12-21 (the framing matches OpenOCD's xds110.c):
  command interface 2: bulk OUT 0x02, bulk IN 0x83
    request:  0x2A, u16 LE length of what follows, command byte, parameters
    reply:    0x2A, u16 LE length, i32 LE error code (0 = ok), data
  data interface 6: bulk IN 0x87 carries the EnergyTrace sample stream
Commands used (parameters little endian):
  0x28 open for EnergyTrace     0x02 close           0x03 version -> u32 firmware, u16 hardware id
  0x46 ET hardware info -> u32 type, u8 flags        0x22 DC-DC MCU version -> u32
  0x24 set target supply (u16 mV)                    0x30 range (u8)      0x31 digital mode (u8)
  0x1D ET setup (u8, u8, u32 Hz, u8)                 0x1E calibrate (u16 code) -> u32 ticks, u32 samples
  0x1F start    0x20 stop    0x21 cleanup
Not traced, so not offered here: power down, restart and JTAG isolate (etcap's --power-cycle and
--isolate need the TI backend).
"""
import ctypes as C
import ctypes.util
import os
import struct

VID, PID = 0x0451, 0xBEF3
CMD_IF, DATA_IF = 2, 6
EP_OUT, EP_IN, EP_DATA = 0x02, 0x83, 0x87
TIMEOUT_MS = 4000
LIBUSB_ERROR_TIMEOUT = -7
LIBUSB_ERROR_ACCESS, LIBUSB_ERROR_NOT_SUPPORTED = -3, -12


def _load_libusb():
    cands = [os.environ.get("FRL_LIBUSB"), C.util.find_library("usb-1.0"),
             "/opt/homebrew/lib/libusb-1.0.0.dylib", "/usr/local/lib/libusb-1.0.0.dylib",
             "libusb-1.0.so.0", "libusb-1.0.so"]
    errs = []
    for c in cands:
        if not c:
            continue
        try:
            return C.CDLL(c)
        except OSError as e:
            errs.append(f"{c}: {e}")
    raise OSError("libusb-1.0 not found (macOS: brew install libusb; Debian or Raspberry Pi OS: "
                  "sudo apt install libusb-1.0-0; or set FRL_LIBUSB to its path). Tried: " + "; ".join(errs))


class _DevDesc(C.Structure):
    _fields_ = [("bLength", C.c_uint8), ("bDescriptorType", C.c_uint8), ("bcdUSB", C.c_uint16),
                ("bDeviceClass", C.c_uint8), ("bDeviceSubClass", C.c_uint8), ("bDeviceProtocol", C.c_uint8),
                ("bMaxPacketSize0", C.c_uint8), ("idVendor", C.c_uint16), ("idProduct", C.c_uint16),
                ("bcdDevice", C.c_uint16), ("iManufacturer", C.c_uint8), ("iProduct", C.c_uint8),
                ("iSerialNumber", C.c_uint8), ("bNumConfigurations", C.c_uint8)]


class _Usb:
    def __init__(self):
        L = self.L = _load_libusb()
        L.libusb_init.argtypes = [C.POINTER(C.c_void_p)]
        L.libusb_get_device_list.argtypes = [C.c_void_p, C.POINTER(C.POINTER(C.c_void_p))]
        L.libusb_get_device_list.restype = C.c_ssize_t
        L.libusb_free_device_list.argtypes = [C.POINTER(C.c_void_p), C.c_int]
        L.libusb_get_device_descriptor.argtypes = [C.c_void_p, C.POINTER(_DevDesc)]
        L.libusb_get_bus_number.argtypes = [C.c_void_p]; L.libusb_get_bus_number.restype = C.c_uint8
        L.libusb_get_port_numbers.argtypes = [C.c_void_p, C.POINTER(C.c_uint8), C.c_int]
        L.libusb_open.argtypes = [C.c_void_p, C.POINTER(C.c_void_p)]
        L.libusb_close.argtypes = [C.c_void_p]
        L.libusb_get_string_descriptor_ascii.argtypes = [C.c_void_p, C.c_uint8, C.c_char_p, C.c_int]
        L.libusb_claim_interface.argtypes = [C.c_void_p, C.c_int]
        L.libusb_release_interface.argtypes = [C.c_void_p, C.c_int]
        L.libusb_bulk_transfer.argtypes = [C.c_void_p, C.c_uint8, C.c_void_p, C.c_int, C.POINTER(C.c_int), C.c_uint]
        L.libusb_strerror.argtypes = [C.c_int]; L.libusb_strerror.restype = C.c_char_p
        if hasattr(L, "libusb_set_auto_detach_kernel_driver"):
            L.libusb_set_auto_detach_kernel_driver.argtypes = [C.c_void_p, C.c_int]
        self.ctx = C.c_void_p()
        rc = L.libusb_init(C.byref(self.ctx))
        if rc != 0:
            raise OSError(f"libusb_init: {rc}")

    def probes(self):
        """[(serial, product, location, open error)] for every XDS110 on USB. Opens each device only to read its strings;
        an opened probe with an empty serial is hung; a non-zero open error means nothing was read."""
        L = self.L; lst = C.POINTER(C.c_void_p)(); n = L.libusb_get_device_list(self.ctx, C.byref(lst)); out = []
        try:
            for i in range(n):
                d = _DevDesc()
                if L.libusb_get_device_descriptor(lst[i], C.byref(d)) != 0 or (d.idVendor, d.idProduct) != (VID, PID):
                    continue
                where = self._location(lst[i]); h = C.c_void_p()
                rc = L.libusb_open(lst[i], C.byref(h))
                if rc != 0:
                    out.append(("", "", where, rc)); continue
                s = self._string(h, d.iSerialNumber); p = self._string(h, d.iProduct); L.libusb_close(h)
                out.append((s, p, where, 0))
        finally:
            L.libusb_free_device_list(lst, 1)
        return out

    def _location(self, dev):
        """Where the probe is plugged in, in uhubctl's words: "hub 0-1.4 port 3"."""
        ports = (C.c_uint8 * 7)(); n = self.L.libusb_get_port_numbers(dev, ports, 7); bus = self.L.libusb_get_bus_number(dev)
        path = [str(ports[k]) for k in range(max(n, 0))]
        if len(path) < 2:
            return f"bus {bus} port {'.'.join(path) or '?'}"
        return f"hub {bus}-{'.'.join(path[:-1])} port {path[-1]}"

    def _string(self, h, idx):
        if not idx:
            return ""
        b = C.create_string_buffer(256); r = self.L.libusb_get_string_descriptor_ascii(h, idx, b, 256)
        return b.raw[:r].decode(errors="replace") if r > 0 else ""

    def open(self, serial):
        L = self.L; lst = C.POINTER(C.c_void_p)(); n = L.libusb_get_device_list(self.ctx, C.byref(lst))
        try:
            for i in range(n):
                d = _DevDesc()
                if L.libusb_get_device_descriptor(lst[i], C.byref(d)) != 0 or (d.idVendor, d.idProduct) != (VID, PID):
                    continue
                h = C.c_void_p()
                if L.libusb_open(lst[i], C.byref(h)) != 0:
                    continue
                if self._string(h, d.iSerialNumber) == serial:
                    return h
                L.libusb_close(h)
        finally:
            L.libusb_free_device_list(lst, 1)
        raise OSError(f"no XDS110 with serial {serial} on USB (or it could not be opened)")


class NativeProbe:
    """Same calls as etcap.Probe on TI's driver; the handle arguments are accepted and ignored."""
    backend = "native"

    def __init__(self, serial, et=True):
        if not et:
            raise ValueError("only EnergyTrace mode is implemented")
        self.usb = _Usb(); L = self.L = self.usb.L
        self.serial = serial; self.h = C.c_void_p(1); self.hw_id = None
        self.dev = self.usb.open(serial)
        if hasattr(L, "libusb_set_auto_detach_kernel_driver"):
            L.libusb_set_auto_detach_kernel_driver(self.dev, 1)
        self.claimed = []
        for i in (CMD_IF, DATA_IF):
            rc = L.libusb_claim_interface(self.dev, i)
            if rc != 0:
                self._release()
                raise OSError(f"claim interface {i} of {serial}: {L.libusb_strerror(rc).decode()} (is CCStudio, "
                              "UniFlash, OpenOCD or another capture using this probe?)")
            self.claimed.append(i)
        rc, _ = self.cmd(0x28)
        if rc != 0:
            self._release()
            raise RuntimeError(f"open {serial} for EnergyTrace failed: {rc}")

    # transport
    def _bulk(self, ep, data_or_len, timeout=TIMEOUT_MS):
        n = C.c_int(0)
        if isinstance(data_or_len, (bytes, bytearray)):
            buf = C.create_string_buffer(bytes(data_or_len), len(data_or_len))
            rc = self.L.libusb_bulk_transfer(self.dev, ep, buf, len(data_or_len), C.byref(n), timeout)
            return rc, n.value
        buf = C.create_string_buffer(data_or_len)
        rc = self.L.libusb_bulk_transfer(self.dev, ep, buf, data_or_len, C.byref(n), timeout)
        return rc, buf.raw[:n.value]

    def cmd(self, code, params=b""):
        body = bytes([code]) + params
        rc, _ = self._bulk(EP_OUT, b"\x2a" + struct.pack("<H", len(body)) + body)
        if rc != 0:
            raise OSError(f"command {code:#04x}: USB write {self.L.libusb_strerror(rc).decode()}")
        rc, r = self._bulk(EP_IN, 4096)
        if rc != 0:
            raise OSError(f"command {code:#04x}: USB read {self.L.libusb_strerror(rc).decode()}")
        if len(r) < 7 or r[0] != 0x2A:
            raise OSError(f"command {code:#04x}: bad reply {r.hex()}")
        ln = struct.unpack_from("<H", r, 1)[0]
        err = struct.unpack_from("<i", r, 3)[0]
        return err, r[7:3 + ln]

    def _release(self):
        for i in reversed(self.claimed):
            self.L.libusb_release_interface(self.dev, i)
        self.claimed = []
        if self.dev:
            self.L.libusb_close(self.dev); self.dev = None

    def close(self):
        if self.dev:
            try:
                self.cmd(0x02)
            finally:
                self._release()

    # the calls etcap.capture() makes
    def info(self):
        _, v = self.cmd(0x03); fw, hw = struct.unpack_from("<IH", v)
        rc, e = self.cmd(0x46); et_type, flags = struct.unpack_from("<IB", e) if rc == 0 else (0, 0)
        mcu = None
        if hw == 0x28:   # ET-MSP probes only. An HDR probe (hardware id 0x21 or 0x23) never answers 0x22:
            # on 2026-12-21 the LP-XDS110ET timed out on it and stopped answering USB. TI's HDR path never sends it.
            _, m = self.cmd(0x22); mcu = struct.unpack_from("<I", m)[0] if len(m) >= 4 else 0
        return {"serial": self.serial, "fw": ".".join(f"{(fw >> s) & 0xff:x}" for s in (24, 16, 8, 0)),
                "hw_id": hw, "et_rc": rc, "et_type": et_type, "et_flags": flags, "dcdc_mcu": mcu, "backend": "native"}

    def ET_DCDC_SetVcc(self, h, mv): return self.cmd(0x24, struct.pack("<H", mv))[0]
    def ET_Setup_Range(self, h, r): return self.cmd(0x30, bytes([r]))[0]
    def ET_Setup_Dig(self, h, d): return self.cmd(0x31, bytes([d]))[0]
    def ET_Setup(self, h, a, hz, b, c):
        # Byte order as TI's driver sends it (trace 2026-12-21): two zero bytes, u32 Hz, one zero byte.
        # Which of a, b, c goes in which zero byte is not known; etcap passes 0 for all three.
        return self.cmd(0x1D, struct.pack("<BBIB", a, b, hz, c))[0]
    def ET_Start(self, h): return self.cmd(0x1F)[0]
    def ET_Stop(self, h): return self.cmd(0x20)[0]
    def ET_Cleanup(self, h): return self.cmd(0x21)[0]

    def ET_Calibrate(self, h, code, ticks_ref, n_ref):
        rc, d = self.cmd(0x1E, struct.pack("<H", code))
        if rc == 0:
            t, n = struct.unpack_from("<II", d); ticks_ref._obj.value = t; n_ref._obj.value = n
        return rc

    def XDS_ReadDataPort(self, h, buf, size, n_ref):
        n = C.c_int(0)
        rc = self.L.libusb_bulk_transfer(self.dev, EP_DATA, buf, size, C.byref(n), 500)
        n_ref._obj.value = n.value
        if rc == LIBUSB_ERROR_TIMEOUT and n.value > 0:
            rc = 0
        return rc

    def ET_DCDC_PowerDownMCU(self, h): raise NotImplementedError("--power-cycle needs --backend ti")
    ET_DCDC_RestartMCU = ET_DCDC_PowerDownMCU
    def XDS_JTAGIsolate(self, h, on): raise NotImplementedError("--isolate needs --backend ti")


def list_probes():
    return _Usb().probes()
