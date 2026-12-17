"""Read result blocks from the firmware over the probe's serial port and compare with a CMAC computed on the Mac.
   python check.py <port> <saved main-flash.bin> <out log> [blocks]"""
import sys, time, serial
from cryptography.hazmat.primitives.cmac import CMAC
from cryptography.hazmat.primitives.ciphers import algorithms
KEY = bytes.fromhex("2b7e151628aed2a6abf7158809cf4f3c")
def mac(b): c = CMAC(algorithms.AES(KEY)); c.update(b); return c.finalize().hex()
port, binf, out = sys.argv[1:4]; want = int(sys.argv[4]) if len(sys.argv) > 4 else 2
img = open(binf, "rb").read()[:8192]
bad = bytearray(img); bad[0] ^= 1
exp_ok, exp_bad = mac(img), mac(bytes(bad))
ser = serial.Serial(port, 115200, timeout=1); ser.reset_input_buffer()
txt = ""; t0 = time.time()
while txt.count("END") < want + 1 and time.time() - t0 < 30: txt += ser.read(256).decode("ascii", "replace")
blocks = [b for b in txt.split("BEGIN")[1:] if "END" in b][-want:]
lines = []; fails = 0
for b in blocks:
    kv = dict(l.split("=", 1) for l in b.replace("\r", "").split("\n") if "=" in l)
    ticks = int(kv["flash_ticks"].split(",")[0]); rf = [int(x) for x in kv["rfc_ticks"].split(",")]
    r = [kv["rfc_ok"] == "4", kv["flash_cmac"] == exp_ok, kv["tamper_cmac"] == exp_bad, kv["flash_cmac"] != kv["tamper_cmac"], kv["repeat_same"] == "1"]
    fails += r.count(False)
    lines.append("pass=%s rfc_ok=%s flash_match_mac=%s tamper_match_mac=%s tamper_differs=%s repeat_same=%s flash_cmac_ticks=%d us_per_kB=%.1f rfc_block_ticks=%s"
                 % (kv["pass"] if "pass" in kv else b.split()[0].split("=")[-1], *r, ticks, ticks / 120.0 / 8.0, rf))
res = "mac_expected=%s\nmac_tampered=%s\n%s\nchecks_failed=%d blocks=%d\n" % (exp_ok, exp_bad, "\n".join(lines), fails, len(blocks))
open(out, "w").write(res); print(res)
sys.exit(1 if fails or not blocks else 0)
