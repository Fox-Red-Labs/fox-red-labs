#!/usr/bin/env python3
"""Capture EnergyTrace current from a TI XDS110-ET debug probe on macOS or Linux, with no IDE.

  python3 tools/energytrace/etcap.py --list
  python3 tools/energytrace/etcap.py --serial PROBE018 --seconds 10 --csv out.csv [--json out.json] [--mv 3300] [--hz 2000]

Two backends. The default, --backend native, talks to the probe over USB with libusb
(tools/energytrace/xds110_usb.py): no CCStudio and no Rosetta, native on Apple silicon, Intel Macs
and Linux, including Arm boards such as a Raspberry Pi. --backend ti uses CCStudio's own driver
library as described below; it is kept as the reference the native backend is checked against.

How the ti backend works. CCStudio ships the XDS110 driver as a plain shared library
(ccs_base/common/uscif/libjscxds110.dylib on macOS, .so on Linux) with C entry points for
EnergyTrace: XDS_Open, ET_HardwareInfo, ET_DCDC_SetVcc, ET_Setup_Range, ET_Setup_Dig, ET_Setup,
ET_Calibrate, ET_Start, XDS_ReadDataPort, ET_Stop, ET_Cleanup, XDS_Close. This script calls them
through ctypes, decodes the probe's data-port stream, and converts tick counts to current with the
same two-point calibration CCStudio's own library uses for this probe type (open circuit and the
probe's internal 2200 ohm load, worked out from libenergytraceccs on 2026-10-07).

Stream format seen on XDS110 firmware 3.0.0.43, probe hardware id 0x28 (MSPM0 LaunchPad kits):
  byte>>5 == 1: 3 bytes, header, bytes 1..2 = sampling rate in Hz (little endian)
  byte>>5 == 2: 1 byte, epoch marker every 256 samples
  byte>>5 == 3: 4 bytes: 0x70, sample counter mod 256, tick count for this sample, flags
                A sample with no tick sends no record, so the counter jumps; those samples count as zero ticks.
                The CSV has one row per sample, and a row can read slightly below zero (0 ticks less the calibration offset).

Apple silicon and --backend ti: the XDS110 driver in CCStudio 21.0.1 for macOS is an Intel (x86_64) build, and an
arm64 Python cannot load it ("incompatible architecture"). On an Apple silicon Mac the script
starts itself again under Rosetta 2 with a Python that has an Intel slice (macOS's /usr/bin/python3
has one). Rosetta must be installed: softwareupdate --install-rosetta --agree-to-license.

Known limits: the probe supplies the target at the voltage you ask for (3.3 V by default; the
LaunchPad target must be powered through the probe for the reading to mean anything). Only the
ET-MSP style probe stream (hardware id 0x28) and the fixed-setting HDR probe (0x23, the LP-XDS110ET, native backend, tools/energytrace/hdr.py) are decoded.
A chip that a debugger has touched stays out of STANDBY and STOP until a power-on reset; the probe's
XDS_PowerIsolate command does nothing on an embedded LaunchPad probe, so --power-cycle cannot force one.
Open question (2026-10-07): a sleeping LP-MSPM0L1306 reads 1.506 mA, equal to the probe's 2,200 ohm
calibration load; until the J101 jumper test is done, treat 1.5 mA as a possible floor in every reading.
"""
import argparse, ctypes as C, json, os, platform, statistics, subprocess, sys, time

CCS = os.environ.get("FRL_CCS_ROOT") or os.environ.get("CCS_ROOT", "/Applications/ti/ccs2101/ccs")   # FRL_CCS_ROOT: a reader's CCStudio folder
USCIF = os.path.join(CCS, "ccs_base", "common", "uscif")
LIB = os.path.join(USCIF, "libjscxds110.dylib" if platform.system() == "Darwin" else "libjscxds110.so")

def _archs(path):
    r = subprocess.run(["lipo", "-archs", os.path.realpath(path)], capture_output=True, text=True)
    return r.stdout.split() if r.returncode == 0 else []


def run_under_driver_arch():
    """On an Apple silicon Mac with an Intel-only driver, start this script again under Rosetta 2."""
    if platform.system() != "Darwin" or platform.machine() != "arm64" or not os.path.exists(LIB):
        return
    lib = _archs(LIB)
    if "arm64" in lib or "x86_64" not in lib:
        return
    if os.environ.get("FRL_ETCAP_ROSETTA"):
        sys.exit("etcap: still arm64 after starting under Rosetta; is Rosetta 2 installed?")
    for py in (sys.executable, "/usr/bin/python3"):
        if py and "x86_64" in _archs(py):
            env = dict(os.environ, FRL_ETCAP_ROSETTA="1")
            os.execve("/usr/bin/arch", ["arch", "-x86_64", py, os.path.abspath(__file__)] + sys.argv[1:], env)
    sys.exit("etcap: the XDS110 driver at " + LIB + " is Intel only, and no Python with an Intel slice was found. "
             "Use macOS's /usr/bin/python3 (it has one) and install Rosetta 2: softwareupdate --install-rosetta --agree-to-license")


ERRORS = {-640: "ET mode not supported on this probe or device", -641: "invalid sampling frequency",
          -642: "ET slave timed out", -643: "ET slave not reachable", -644: "ET internal error"}


class Probe:
    def __init__(self, serial, et=True):
        os.chdir(USCIF)  # the driver loads libusb from ../bin relative to its own folder
        self.L = L = C.CDLL(LIB)
        def fn(name, args, res=C.c_int):
            f = getattr(L, name); f.argtypes = args; f.restype = res; return f
        self.XDS_Open = fn("XDS_Open", [C.POINTER(C.c_void_p), C.c_int, C.c_char_p, C.c_bool])
        self.XDS_Close = fn("XDS_Close", [C.POINTER(C.c_void_p)])
        self.XDS_Version = fn("XDS_Version", [C.c_void_p, C.POINTER(C.c_uint32), C.POINTER(C.c_uint32)])
        self.ET_HardwareInfo = fn("ET_HardwareInfo", [C.c_void_p, C.POINTER(C.c_uint32), C.POINTER(C.c_uint8)])
        self.ET_DCDC_GetMCUVersion = fn("ET_DCDC_GetMCUVersion", [C.c_void_p, C.POINTER(C.c_uint32)])
        self.ET_DCDC_SetVcc = fn("ET_DCDC_SetVcc", [C.c_void_p, C.c_uint16])
        self.ET_DCDC_PowerDownMCU = fn("ET_DCDC_PowerDownMCU", [C.c_void_p]); self.ET_DCDC_RestartMCU = fn("ET_DCDC_RestartMCU", [C.c_void_p])
        self.XDS_JTAGIsolate = fn("XDS_JTAGIsolate", [C.c_void_p, C.c_uint8])
        self.ET_Setup_Range = fn("ET_Setup_Range", [C.c_void_p, C.c_uint8])
        self.ET_Setup_Dig = fn("ET_Setup_Dig", [C.c_void_p, C.c_uint8])
        self.ET_Setup = fn("ET_Setup", [C.c_void_p, C.c_uint8, C.c_uint32, C.c_uint8, C.c_uint8])
        self.ET_Calibrate = fn("ET_Calibrate", [C.c_void_p, C.c_uint16, C.POINTER(C.c_uint32), C.POINTER(C.c_uint32)])
        self.ET_Start = fn("ET_Start", [C.c_void_p]); self.ET_Stop = fn("ET_Stop", [C.c_void_p]); self.ET_Cleanup = fn("ET_Cleanup", [C.c_void_p])
        self.XDS_ReadDataPort = fn("XDS_ReadDataPort", [C.c_void_p, C.c_char_p, C.c_uint32, C.POINTER(C.c_int)])
        self.h = C.c_void_p()
        rc = self.XDS_Open(C.byref(self.h), 0, serial.encode(), et)
        if rc != 0:
            raise RuntimeError(f"XDS_Open({serial}) failed: {rc}")
        self.serial = serial

    def close(self):
        if self.h.value:
            self.XDS_Close(C.byref(self.h))

    def info(self):
        fw = C.c_uint32(); hw = C.c_uint32(); self.XDS_Version(self.h, C.byref(fw), C.byref(hw))
        et = C.c_uint32(); flags = C.c_uint8(); rc = self.ET_HardwareInfo(self.h, C.byref(et), C.byref(flags))
        mcu = C.c_uint32()
        if hw.value == 0x28:   # DC-DC MCU query is ET-MSP only; an HDR probe (0x21, 0x23) stops answering after it
            self.ET_DCDC_GetMCUVersion(self.h, C.byref(mcu))
        return {"serial": self.serial, "fw": f"{fw.value >> 24}.{(fw.value >> 16) & 0xff}.{(fw.value >> 8) & 0xff}.{fw.value & 0xff}",
                "hw_id": hw.value, "et_rc": rc, "et_type": et.value, "et_flags": flags.value, "dcdc_mcu": mcu.value}


def rc_text(rc):
    return "ok" if rc == 0 else ERRORS.get(rc, f"error {rc}")


def list_probes():
    """Print every XDS110 from its USB strings only, for either backend: opening each probe for EnergyTrace with TI's
    driver hung two of them on 2026-12-21. Returns 1 when a serial could not be read, and says why."""
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import xds110_usb
    code = 0
    replug = "unplug that board's USB cable for 10 s; do not cycle the hub port, it does not cut power"
    for serial, product, where, rc in xds110_usb.list_probes():
        if serial:
            print(f"{serial}: {product}")
            continue
        code = 1
        if rc in (xds110_usb.LIBUSB_ERROR_ACCESS, xds110_usb.LIBUSB_ERROR_NOT_SUPPORTED):
            print(f"{where}: this user may not open the probe (libusb error {rc}); on Linux install the udev rule "
                  "(docs/install-routes.md, \"Linux: let your user open the probe\"); elsewhere check the XDS110 driver "
                  "and that no other program holds the probe")
        elif rc:
            print(f"{where}: could not open the probe (libusb error {rc}); if no other program holds it, {replug}")
        else:
            print(f"{where}: not answering ({replug})")
    return code


def decode(data):
    """Returns (tick count of every sample, header hz or None).

    The probe sends a data record only for a sample with at least one tick; byte 1 of the record is the sample counter
    modulo 256. A jump in the counter is that many samples with no tick, returned as zeros, so a mean is over real time.
    Averaging the records alone read high below about 0.19 mA on the ET-MSP probe (found 2026-12-31). A run of more than
    255 samples with no tick would wrap the counter unseen; epoch_samples() is the check for that."""
    i, ticks, hdr_hz, last = 0, [], None, None
    while i < len(data):
        t = data[i] >> 5
        if t == 3 and i + 3 < len(data):
            if last is not None:
                ticks.extend([0] * ((data[i + 1] - last - 1) % 256))
            last = data[i + 1]
            ticks.append(data[i + 2]); i += 4
        elif t == 2:
            i += 1
        elif t == 1 and i + 2 < len(data):
            hdr_hz = data[i + 1] | (data[i + 2] << 8); i += 3
        else:
            i += 1
    return ticks, hdr_hz


def epoch_samples(data):
    """Samples the stream's epoch markers (one each 256 samples) account for."""
    i, n = 0, 0
    while i < len(data):
        t = data[i] >> 5
        n += t == 2
        i += 4 if t == 3 and i + 3 < len(data) else 3 if t == 1 and i + 2 < len(data) else 1
    return n * 256


def open_probe(serial, backend="native"):
    if backend == "native":
        sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
        import xds110_usb
        return xds110_usb.NativeProbe(serial)
    return Probe(serial, et=True)


def capture(serial, seconds, mv, hz, csv_path=None, json_path=None, quiet=False, power_cycle=False, isolate=False, backend="native", *, preview=None):
    """Optional ET-MSP observer. Its feed method must not block the USB reader."""
    p = open_probe(serial, backend)
    try:
        info = p.info()
        if preview is not None and (backend != "native" or info["hw_id"] != 0x28):
            raise RuntimeError("live preview requires a native ET-MSP probe (0x28)")
        if info["hw_id"] in (0x21, 0x23):
            if backend != "native":
                raise RuntimeError(f"probe {serial} is an EnergyTrace HDR probe; use --backend native")
            return capture_hdr(p, info, serial, seconds, csv_path, json_path, quiet)
        if info["et_rc"] != 0:
            raise RuntimeError(f"probe {serial} reports no EnergyTrace ({rc_text(info['et_rc'])})")
        steps = []
        if power_cycle:
            steps.append(("power down target", p.ET_DCDC_PowerDownMCU(p.h))); time.sleep(1.0)
            steps.append(("restart DC-DC controller", p.ET_DCDC_RestartMCU(p.h))); time.sleep(0.5)
        if isolate:
            steps.append(("isolate JTAG/SWD pins", p.XDS_JTAGIsolate(p.h, 1)))
        steps += [("set target supply %d mV" % mv, p.ET_DCDC_SetVcc(p.h, mv)), ("range 0", p.ET_Setup_Range(p.h, 0)),
                 ("digital mode 2", p.ET_Setup_Dig(p.h, 2)), ("setup %d Hz" % hz, p.ET_Setup(p.h, 0, hz, 0, 0))]
        for name, rc in steps:
            if not quiet: print(f"{name}: {rc_text(rc)}", file=sys.stderr)
        bad = [f"{name}: {rc_text(rc)}" for name, rc in steps if rc != 0]
        if bad:
            raise RuntimeError("probe refused a setup step, no capture: " + "; ".join(bad))
        # Calibration: the probe measures its own tick rate with no load (code 0) and with its 2200 ohm load (code 1).
        cal = {}
        for code in (1, 0):
            t = C.c_uint32(); n = C.c_uint32(); rc = p.ET_Calibrate(p.h, code, C.byref(t), C.byref(n))
            if rc != 0: raise RuntimeError(f"calibration {code} failed: {rc_text(rc)}")
            cal[code] = (t.value, n.value)
        norm = lambda tk, n: tk / (1000.0 * (n / hz))        # ticks per millisecond, as CCStudio's library computes it
        thr0, thr1 = norm(*cal[0]), norm(*cal[1]); i1 = mv / 2200.0 * 1e6   # nA through the 2200 ohm load
        grad = i1 / (thr1 - thr0)                                 # nA per (tick per ms)
        if preview is not None:
            preview.calibrate(hz, thr0, grad)
        rc = p.ET_Start(p.h)
        if rc != 0: raise RuntimeError(f"ET_Start failed: {rc_text(rc)}")
        buf = C.create_string_buffer(0x186a0); n = C.c_int(); chunks = []; t0 = time.time()
        calls = errs = empties = 0; last_data = t0; rcs = {}; log = []
        try:
            while time.time() - t0 < seconds:
                rc = p.XDS_ReadDataPort(p.h, buf, len(buf), C.byref(n)); calls += 1
                if rc == 0 and n.value > 0:
                    chunks.append(buf.raw[:n.value]); last_data = time.time(); log.append((round(last_data - t0, 3), n.value))
                    if preview is not None:
                        preview.feed(chunks[-1])
                elif rc != 0:
                    errs += 1; rcs[rc] = rcs.get(rc, 0) + 1
                    if time.time() - last_data > 2.0:   # the stream died: try to restart it rather than wait out the clock
                        p.ET_Stop(p.h); p.ET_Start(p.h); last_data = time.time(); log.append((round(last_data - t0, 3), "restart"))
                else:
                    empties += 1
        finally:
            try:
                p.ET_Stop(p.h)
            finally:
                p.ET_Cleanup(p.h)
        readstats = {"calls": calls, "errors": errs, "error_codes": rcs, "empty_reads": empties, "chunks": len(chunks),
                     "last_data_s": round(last_data - t0, 3), "log_tail": log[-8:]}
    finally:
        p.close()
    data = b"".join(chunks); ticks, hdr_hz = decode(data)
    rate = hdr_hz or hz
    ma = [((tk * rate / 1000.0) - thr0) * grad / 1e6 for tk in ticks]
    dt_ms = 1000.0 / rate
    energy_uj = sum(c * mv / 1000.0 * dt_ms for c in ma)   # mA * V * ms = uJ
    epochs = epoch_samples(data)
    if epochs and abs(len(ticks) - epochs) > 512:
        print(f"etcap: warning: the sample counter gives {len(ticks)} samples and the epoch markers {epochs}; do not use this capture", file=sys.stderr)
    summary = {"serial": serial, "backend": backend, "probe": info, "mv": mv, "hz": rate, "seconds_requested": seconds, "read": readstats,
               "samples": len(ticks), "epoch_samples": epochs, "seconds_captured": len(ticks) * dt_ms / 1000.0,
               "calibration": {"open_ticks_per_ms": thr0, "load2200_ticks_per_ms": thr1, "na_per_tick_per_ms": grad, "raw": cal},
               "mean_mA": statistics.mean(ma) if ma else None, "min_mA": min(ma) if ma else None, "max_mA": max(ma) if ma else None,
               "energy_uJ": energy_uj, "bytes": len(data)}
    if csv_path:
        with open(csv_path, "w") as f:
            f.write("t_ms,ticks,current_mA\n")
            for k, (tk, c) in enumerate(zip(ticks, ma)):
                f.write(f"{k * dt_ms:.3f},{tk},{c:.4f}\n")
    if json_path:
        with open(json_path, "w") as f: json.dump(summary, f, indent=1)
    return summary


def capture_hdr(p, info, serial, seconds, csv_path=None, json_path=None, quiet=False):
    """HDR probes (LP-XDS110ET, hardware id 0x23): fixed 3.3 V, range 0, 256 kSa/s. See hdr.py.
    Closes the probe. The CSV holds one row per millisecond (mean of 256 samples)."""
    import struct
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import hdr
    if info["hw_id"] != 0x23:
        p.close(); raise RuntimeError(f"hardware id {info['hw_id']:#x}: only the fixed-setting HDR probe (0x23) is tested")
    mv = 3300
    try:
        steps = [("range 0", p.cmd(0x30, b"\x00")[0]), ("digital mode 1", p.cmd(0x31, b"\x01")[0]),
                 ("setup 48000 Hz", p.cmd(0x1D, struct.pack("<BBIB", 1, 0, 48000, 0))[0])]
        for name, rc in steps:
            if not quiet: print(f"{name}: {rc_text(rc)}", file=sys.stderr)
        bad = [f"{name}: {rc_text(rc)}" for name, rc in steps if rc != 0]
        if bad:
            raise RuntimeError("probe refused a setup step, no capture: " + "; ".join(bad))
        res = []
        for ohms, code in hdr.loads(0):
            rc, d = p.cmd(0x1E, struct.pack("<H", code))
            if rc != 0: raise RuntimeError(f"calibration code {code} failed: {rc_text(rc)}")
            res.append(struct.unpack_from("<II", d))
        lines, pts = hdr.calib_lines(res, mv, 0)
        dec = hdr.HdrDecoder(lines, mv)
        rc = p.ET_Start(0)
        if rc != 0: raise RuntimeError(f"ET_Start failed: {rc_text(rc)}")
        buf = C.create_string_buffer(0x186a0); n = C.c_int(); t0 = time.time(); errs = 0; nbytes = 0
        while time.time() - t0 < seconds:
            rc = p.XDS_ReadDataPort(0, buf, len(buf), C.byref(n))
            if n.value:
                dec.feed(buf.raw[:n.value]); nbytes += n.value
            elif rc:
                errs += 1
        p.ET_Stop(0); time.sleep(0.5); p.ET_Cleanup(0)
    finally:
        p.close()
    na = dec.na; rate = 256000
    ms = [sum(na[k:k + 256]) / 256 / 1e6 for k in range(0, len(na) - 255, 256)]
    summary = {"serial": serial, "backend": "native", "probe": info, "mv": mv, "hz": rate, "seconds_requested": seconds,
               "read": {"errors": errs, "bytes": nbytes, "records": dec.counts, "config_hz": dec.config_hz},
               "samples": len(na), "seconds_captured": len(na) / rate,
               "calibration": {"points_code_nA": pts, "lines_slope_offset": lines, "raw": res},
               "mean_mA": sum(na) / len(na) / 1e6 if na else None, "min_mA": min(na) / 1e6 if na else None,
               "max_mA": max(na) / 1e6 if na else None, "energy_uJ": dec.energy / 10}
    if csv_path:
        with open(csv_path, "w") as f:
            f.write("t_ms,current_mA\n")
            for k, c in enumerate(ms):
                f.write(f"{k + 1},{c:.6f}\n")
    if json_path:
        with open(json_path, "w") as f: json.dump(summary, f, indent=1)
    return summary


def main():
    ap = argparse.ArgumentParser(description=(__doc__ or "").split("\n")[0])
    ap.add_argument("--list", action="store_true", help="list attached XDS110 probes by their USB strings; opens no probe for EnergyTrace")
    ap.add_argument("--serial", help="probe serial number, as in --list")
    ap.add_argument("--seconds", type=float, default=5.0); ap.add_argument("--mv", type=int, default=3300, help="target supply from the probe, mV")
    ap.add_argument("--hz", type=int, default=2000, help="sampling rate; 2000 is the ET-MSP probe's native rate")
    ap.add_argument("--csv"); ap.add_argument("--json"); ap.add_argument("--quiet", action="store_true")
    ap.add_argument("--power-cycle", action="store_true", help="cut and restore the probe supply first, so the target starts from a power-on reset with no debug session")
    ap.add_argument("--isolate", action="store_true", help="float the probe's SWD pins during the capture (ti backend)")
    ap.add_argument("--backend", choices=["native", "ti"], default="native",
                    help="native: libusb, no CCStudio needed (default); ti: CCStudio's driver library")
    a = ap.parse_args()
    if (a.power_cycle or a.isolate) and a.backend == "native":
        ap.error("--power-cycle and --isolate need --backend ti")
    if a.list:   # before anything that loads TI's driver
        return list_probes()
    if a.backend == "ti":
        run_under_driver_arch()
    if not a.serial: ap.error("--serial or --list")
    s = capture(a.serial, a.seconds, a.mv, a.hz, os.path.abspath(a.csv) if a.csv else None, os.path.abspath(a.json) if a.json else None, a.quiet, a.power_cycle, a.isolate, a.backend)
    print(f"{s['serial']} ({s['backend']} backend): {s['samples']} samples over {s['seconds_captured']:.2f} s at {s['hz']} Hz, {s['mv']} mV")
    print(f"current: mean {s['mean_mA']:.3f} mA, min {s['min_mA']:.3f}, max {s['max_mA']:.3f}; energy {s['energy_uJ'] / 1000:.2f} mJ")
    if "open_ticks_per_ms" in s["calibration"]:
        print(f"calibration: open {s['calibration']['open_ticks_per_ms']:.3f} ticks/ms, 2200 ohm {s['calibration']['load2200_ticks_per_ms']:.3f} ticks/ms")
    else:
        print("calibration (HDR): " + ", ".join(f"{y / 1e6:.3f} mA at code {x:.0f}" for x, y in s["calibration"]["points_code_nA"]))


if __name__ == "__main__":
    sys.exit(main())
