#!/usr/bin/env python3 -I
"""diff_nonmain.py <backup.bin> <proposed.bin>: names every field of the 512-byte NONMAIN of an MSPM0G518x, lists every differing byte
range with its field, checks the BCR and BSL CRCs independently (JAMCRC = inverted CRC-32, little endian), prints the protection settings."""
import sys, struct, zlib
a = open(sys.argv[1], 'rb').read(); b = open(sys.argv[2], 'rb').read()
assert len(a) == len(b) == 512
BCR = [("bcrConfigID",0,4),("debugAccess",4,2),("swdpMode",6,2),("tifaMode",8,2),("bslPinInvokeEnable",0xA,2),
 ("staticWriteProtectionMainLow",0xC,4),("staticWriteProtectionMainHigh",0x10,4),("staticWriteProtectionNonMain",0x14,2),
 ("debugHold",0x16,2),("CSCexist",0x18,2),("flashBankSwapPolicy",0x1A,2),("fastBootMode",0x1C,2),("bootloaderMode",0x1E,2),
 ("massEraseMode",0x20,2),("factoryResetMode",0x22,2),("passwordMassErase[8]",0x24,32),("passwordFactoryReset[8]",0x44,32),
 ("passwordDebugLock[8]",0x64,32),("bc_reserved_0",0x84,2),("secureBootMode",0x86,2),("userSecureAppStartAddr",0x88,4),
 ("userSecureAppLength",0x8C,4),("userSecureAppHash[8]",0x90,32),("bc_reserved_1",0xB0,4),("BCR CRC (userCfgCRC)",0xB4,4)]
BSL = [("bslConfigID",0x100,4),("interfacePins (8 bytes)",0x104,8),("invoke pin pinData0/1",0x10C,2),("memoryRead",0x10E,2),
 ("bsl password[8]",0x110,32),("BSL plugin, baud, alternate-BSL, security and I2C fields (unchanged by the proposal)",0x130,0x2C),("BSL CRC",0x15C,4)]
FIELDS = BCR + BSL
BSL_END = 0x160
def name(off):
    for n, o, l in FIELDS:
        if o <= off < o + l: return n, o, l
    return None
bad = 0
print("differing bytes (offset from 0x41C00000):")
diffs = [i for i in range(512) if a[i] != b[i]]
groups = {}
for i in diffs:
    f = name(i)
    if f is None: bad += 1; print("  UNNAMED byte at 0x%03X: %02X -> %02X   STOP" % (i, a[i], b[i])); continue
    groups.setdefault(f, []).append(i)
for (n, o, l), idx in groups.items():
    print("  0x%03X..0x%03X  %-34s old %s  new %s" % (o, o+l-1, n, a[o:o+l].hex(), b[o:o+l].hex()))
print("differing bytes: %d in %d field(s); unnamed: %d" % (len(diffs), len(groups), bad))
for tag, img in (("backup", a), ("proposed", b)):
    bcr = zlib.crc32(img[0:0xB4]) ^ 0xFFFFFFFF
    print("%s BCR CRC: stored 0x%08X  independent JAMCRC over 0x000..0x0B3 = 0x%08X  %s" % (tag, struct.unpack('<I', img[0xB4:0xB8])[0], bcr, "OK" if bcr == struct.unpack('<I', img[0xB4:0xB8])[0] else "MISMATCH"))
    bsl = zlib.crc32(img[0x100:0x15C]) ^ 0xFFFFFFFF
    print("%s BSL CRC: stored 0x%08X  independent JAMCRC over 0x100..0x15B = 0x%08X  %s" % (tag, struct.unpack('<I', img[0x15C:0x160])[0], bsl, "OK" if bsl == struct.unpack('<I', img[0x15C:0x160])[0] else "MISMATCH"))
print("bytes outside the BCR and BSL structures all 0xFF in both: %s" % all(img[i] == 0xFF for img in (a, b) for i in range(512) if name(i) is None))
EN = {0xAABB: "enabled (0xAABB)", 0xCCDD: "enabled WITH PASSWORD (0xCCDD)", 0xFFFF: "disabled (0xFFFF)"}


def h(img, o):
    return struct.unpack('<H', img[o:o + 2])[0]


print("\nrecovery-relevant fields (backup -> proposed):")
for label, o, tab in (("debugAccess", 4, EN), ("SWD port (swdpMode)", 6, EN), ("BSL pin invoke", 0xA, EN),
                      ("bootloader (BSL) mode", 0x1E, EN), ("mass erase mode", 0x20, EN), ("factory reset mode", 0x22, EN),
                      ("NONMAIN static write protection", 0x14, {0xAABB: "NOT protected (0xAABB)", 0xFFFF: "PROTECTED (0xFFFF)"})):
    print("  %-34s %s -> %s" % (label, tab.get(h(a, o), hex(h(a, o))), tab.get(h(b, o), hex(h(b, o)))))
for label, o in (("mass-erase password words", 0x24), ("factory-reset password words", 0x44), ("debug-lock password words", 0x64)):
    print("  %-34s %s -> %s" % (label, "all 0xFFFFFFFF" if a[o:o + 32] == b'\xff' * 32 else "SET",
                                "all 0xFFFFFFFF" if b[o:o + 32] == b'\xff' * 32 else "SET"))
print("  %-34s %s" % ("BSL structure 0x100..0x15F", "identical" if a[0x100:0x160] == b[0x100:0x160] else "CHANGED"))
lo = struct.unpack('<I', b[0xC:0x10])[0]
prot = [n for n in range(32) if not lo >> n & 1]
print("  SWP low (bit n = 1 kB sector n, 0 = protected): backup 0x%08X, proposed 0x%08X = sectors %s = main flash 0x0..0x%X" % (
    struct.unpack('<I', a[0xC:0x10])[0], lo, prot, len(prot) * 1024 - 1))
