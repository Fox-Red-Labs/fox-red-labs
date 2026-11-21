#!/usr/bin/env python3
"""Parse the IWRL6432 demo UART stream (magic word, 40-byte header, TLVs).
Usage: tlv_parse.py capture.bin   (or: tlv_parse.py --selftest)
       tlv_parse.py --summary capture.bin   one line per frame: points, tracks, presence, SDK version
Reads the stream of every mmWave L family member (IWRL6432, IWRL6432AOP, IWRL1432, AWRL6432, AWRL1432): the
presence demo in SDK 05.05 writes platform 0xA6432 and the same TLV ids on all of them (motion_detect.c).
Header: magic 8, version, totalPacketLen, platform, frameNumber, timeCpuCycles,
numDetectedObj, numTLVs, subFrameNumber (all uint32 little endian)."""
import struct, sys
MAGIC = bytes([2, 1, 4, 3, 6, 5, 8, 7])
HDR = struct.Struct("<8s8I")

def frames(buf):
    i = 0
    while True:
        i = buf.find(MAGIC, i)
        if i < 0 or i + HDR.size > len(buf):
            return
        h = HDR.unpack_from(buf, i)
        plen = h[2]
        if plen < HDR.size or plen > 65536 or i + plen > len(buf):
            i += 8
            continue
        hd = dict(version=h[1], length=plen, platform=h[3], frame=h[4],
                  cycles=h[5], objs=h[6], ntlv=h[7], subframe=h[8])
        tlvs, p, end = [], i + HDR.size, i + plen
        for _ in range(hd["ntlv"]):
            if p + 8 > end:
                break
            t, n = struct.unpack_from("<II", buf, p)
            tlvs.append((t, n, buf[p + 8:p + 8 + n]))
            p += 8 + n
        yield hd, tlvs
        i += plen

# TLV names from Radar Toolbox 4.00.00.05, Motion_and_Presence_Detection/src/source/motion_detect.h
# (enum starts at 300 = START; 301 = detected points ... 320 = point cloud antenna symbols).
NAMES = {1: "points", 2: "range profile", 3: "noise profile", 6: "stats", 7: "points side info",
         301: "ext points", 302: "range profile major", 303: "range profile minor",
         306: "ext stats", 307: "presence info", 308: "target list", 309: "target index",
         314: "point cloud indices", 315: "enhanced presence indication", 316: "adc samples",
         317: "classifier info", 318: "rx chan compensation", 319: "quick eval info",
         320: "point cloud antenna symbols"}

def decode_presence(b):
    """315: byte 0 then ceil(zones/4) bytes. In the shipped stream: 01 00 = byte0 1, zone byte 0."""
    return {"byte0": b[0], "zone_bytes": list(b[1:])}

def decode_quick_eval(b):
    """319: mpdProc_SceneryParams (sensorPosition 3 floats, sensorOrientation 2 floats,
    numBoundaryBoxes, numBoundaryArcs, numVirtualZones, pad, boundaryBox[] as 6 floats
    x1 x2 y1 y2 z1 z2 ...) then gIsDefCfgUsed (last byte). Only the first box is decoded.
    Layout read from mpdproc.h; the box field order is inferred from the values."""
    pos = struct.unpack_from("<3f", b, 0)
    ori = struct.unpack_from("<2f", b, 12)
    nbox, narc, nzone = b[20], b[21], b[22]
    box = struct.unpack_from("<6f", b, 24) if nbox else None
    return {"sensor_pos": pos, "orientation": ori, "boxes": nbox, "arcs": narc,
            "zones": nzone, "box0": box, "default_cfg_used": b[-1]}

DECODERS = {315: decode_presence, 319: decode_quick_eval}

# The demo writes the same platform word on every family member, so the stream names the family, not the chip.
PLATFORMS = {0xA6432: "mmWave L family (IWRL6432, IWRL6432AOP, IWRL1432, AWRL6432, AWRL1432)"}
TRK = 112  # bytes per track in TLV 308


def sdk_version(word):
    """Header version = major<<24 | minor<<16 | bugfix<<8 | build (motion_detect.c lines 849-852)."""
    return "%d.%d.%d.%d" % (word >> 24, (word >> 16) & 255, (word >> 8) & 255, word & 255)


def decode_frame(hd, tlvs):
    """One frame to a plain dict: points [x, y, z, doppler, snr or None], tracks, presence, zones.
    Reads both point layouts: TLV 1 + 7 (guiMonitor 1, floats) and TLV 301 (compressed, guiMonitor 2)."""
    o = {"frame": hd["frame"], "sdk": sdk_version(hd["version"]), "platform": hd["platform"],
         "family": PLATFORMS.get(hd["platform"], "unknown platform"), "points": [], "tracks": [],
         "presence": None, "zones": [], "tlv_ids": [t for t, _, _ in tlvs]}
    idx = None
    for t, n, b in tlvs:
        if t == 1:
            for j in range(n // 16):
                x, y, z, d = struct.unpack_from("<4f", b, 16 * j)
                o["points"].append([round(x, 3), round(y, 3), round(z, 3), round(d, 3), None, None])
        elif t == 7:
            for p, j in zip(o["points"], range(n // 4)):
                p[4] = struct.unpack_from("<hh", b, 4 * j)[0] / 10  # snr, 0.1 dB
        elif t == 301 and n >= 20:
            xu, du, su, _, _, _ = struct.unpack_from("<ffffHH", b)
            for j in range((n - 20) // 10):
                x, y, z, d, s, _n = struct.unpack_from("<hhhhBB", b, 20 + 10 * j)
                o["points"].append([round(x * xu, 3), round(y * xu, 3), round(z * xu, 3),
                                    round(d * du, 3), round(s * su, 1), None])
        elif t == 308:
            for j in range(n // TRK):
                v = struct.unpack_from("<I9f", b, j * TRK)
                conf = struct.unpack_from("<f", b, j * TRK + TRK - 4)[0]
                o["tracks"].append({"id": v[0], "x": round(v[1], 3), "y": round(v[2], 3), "z": round(v[3], 3),
                                    "vx": round(v[4], 3), "vy": round(v[5], 3), "conf": round(conf, 2)})
        elif t == 309:
            idx = list(b)
        elif t == 315 and n >= 1:
            o["presence"] = b[0]
            o["zones"] = [(b[1 + z // 4] >> (2 * (z % 4))) & 3 for z in range((n - 1) * 4)]
    if idx and len(idx) == len(o["points"]):
        for p, tid in zip(o["points"], idx):
            p[5] = tid if tid < 250 else None
    return o


def summary_line(o):
    return "frame %d sdk %s points %d tracks %d presence %s zones %s tlvs %s" % (
        o["frame"], o["sdk"], len(o["points"]), len(o["tracks"]), o["presence"], o["zones"] or "-", o["tlv_ids"])


def selftest():
    body = struct.pack("<II", 1020, 4) + b"\x01\x02\x03\x04"
    pkt = MAGIC + struct.pack("<8I", 0x05030300, 40 + len(body), 0xA6432, 7, 0, 0, 1, 0) + body
    fs = list(frames(b"junk" + pkt + pkt))
    assert len(fs) == 2 and fs[0][1][0][0] == 1020 and fs[0][0]["frame"] == 7
    # One frame per family member: the demo writes the same header and TLVs on all five, so the bytes are the same.
    p1 = struct.pack("<4f", 0.5, 1.5, 0.25, -0.5)
    tl1 = struct.pack("<II", 1, 16) + p1 + struct.pack("<II", 7, 4) + struct.pack("<hh", 123, 40)
    cp = struct.pack("<ffffHH", 0.01, 0.1, 0.5, 0.5, 1, 0) + struct.pack("<hhhhBB", 100, 250, -20, -3, 40, 2)
    trk = struct.pack("<I9f", 7, 1.0, 2.5, 0.2, 0.1, -0.3, 0, 0, 0, 0) + b"\0" * 68 + struct.pack("<f", 0.9)
    tl2 = (struct.pack("<II", 301, len(cp)) + cp + struct.pack("<II", 308, len(trk)) + trk
           + struct.pack("<II", 309, 1) + bytes([7]) + struct.pack("<II", 315, 2) + bytes([1, 0b01]))
    for chip in ("IWRL6432", "IWRL6432AOP", "IWRL1432", "AWRL6432", "AWRL1432"):
        for tl, nt in ((tl1, 2), (tl2, 4)):
            fr = MAGIC + struct.pack("<8I", 0x05050402, 40 + len(tl), 0xA6432, 9, 0, 1, nt, 0) + tl
            (hd, tlvs), = list(frames(fr))
            o = decode_frame(hd, tlvs)
            assert o["sdk"] == "5.5.4.2" and o["family"].startswith("mmWave L"), chip
            if nt == 2:
                assert o["points"] == [[0.5, 1.5, 0.25, -0.5, 12.3, None]], o["points"]
            else:
                assert o["points"] == [[1.0, 2.5, -0.2, -0.3, 20.0, 7]] and o["presence"] == 1, o
                assert o["tracks"][0]["conf"] == 0.9 and o["zones"][:2] == [1, 0]
    print("selftest ok")

if __name__ == "__main__":
    if sys.argv[1] == "--selftest":
        selftest(); sys.exit()
    if sys.argv[1] == "--summary":
        for hd, tl in frames(open(sys.argv[2], "rb").read()):
            print(summary_line(decode_frame(hd, tl)))
        sys.exit()
    buf = open(sys.argv[1], "rb").read()
    fs = list(frames(buf))
    print(len(fs), "frames,", len(buf), "bytes")
    good = [f for f in fs if f[1] and all(t in NAMES for t, _, _ in f[1])]
    if good:
        for t, n, b in good[0][1]:
            print("TLV", t, NAMES.get(t, "?"), n, "bytes", DECODERS[t](b) if t in DECODERS else "")
    for hd, tl in fs:
        print(hd["frame"], hd["length"], hd["objs"], hd["cycles"], [(t, n) for t, n, _ in tl])
