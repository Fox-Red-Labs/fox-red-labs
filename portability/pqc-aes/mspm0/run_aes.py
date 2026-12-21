#!/usr/bin/env python3
"""Flash the AES image to an LP-MSPM0G3519 or LP-MSPM0G5187 and capture its report from the backchannel UART.

  FRL_PROBE=<your probe's serial> python3 run_aes.py <board> <image folder> <log prefix> [runs=3] [timeout seconds=60]

<board> is mspm0g3519 or mspm0g5187; <image folder> is build_aes.sh's output (image.out). The probe serial is the one
`python3 tools/frl/frl.py detect` lists; FRL_PORT names the serial port if it is not /dev/cu.usbmodem<serial>1.
Each run loads the image with DSLite, resets the chip with OpenOCD, and reads the UART at 115200 until BENCH DONE.
The report goes to <log prefix>.run<k>.txt. Does not restore the board: put your own firmware back with frl.
Run on an LP-MSPM0G3519 on 2026-12-20: three loads, known answers pass. Not run on the LP-MSPM0G5187 since the probe and tool lookup were added.
"""
import os, select, subprocess, sys, termios, time
from pathlib import Path

REPO = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(REPO / "tools" / "frl"))
import labport  # noqa: E402
import toolfind  # noqa: E402


def main():
    if len(sys.argv) < 4 or sys.argv[1] not in ("mspm0g3519", "mspm0g5187"):
        sys.exit(__doc__)
    board, d, prefix = sys.argv[1], Path(sys.argv[2]), sys.argv[3]
    runs = int(sys.argv[4]) if len(sys.argv) > 4 else 3
    limit = float(sys.argv[5]) if len(sys.argv) > 5 else 60.0
    img = d / "image.out"
    if not img.exists():
        sys.exit(f"no {img}: run build_aes.sh {board} first")
    probe = labport.probe(board, required=True)
    port = labport.port(board, required=True)
    ccxml = str(labport.ccxml(board, f"tools/frl/ccxml/{board}_xds110.ccxml"))
    dslite = toolfind.find("dslite")["exe"]
    ocd = toolfind.find("openocd")
    ocd_bin = ocd["exe"]
    root = Path(ocd["path"])
    scripts = next((str(p) for p in (root / "openocd" / "scripts", root / "scripts", root.parent / "openocd" / "scripts") if p.is_dir()), None)
    Path(prefix).parent.mkdir(parents=True, exist_ok=True)
    for k in range(1, runs + 1):
        if subprocess.run([dslite, "flash", "-c", ccxml, "-e", "-f", "-v", str(img)], capture_output=True).returncode:
            print(f"run {k}: flash failed"); continue
        fd = os.open(port, os.O_RDONLY | os.O_NONBLOCK | os.O_NOCTTY)
        a = termios.tcgetattr(fd); a[4] = a[5] = termios.B115200; a[2] |= termios.CLOCAL | termios.CREAD; a[3] = a[0] = a[1] = 0
        termios.tcsetattr(fd, termios.TCSANOW, a); termios.tcflush(fd, termios.TCIFLUSH)
        cmd = [ocd_bin] + (["-s", scripts] if scripts else []) + ["-f", "interface/xds110.cfg", "-c", f"adapter serial {probe}",
               "-c", "adapter speed 2500", "-f", "target/ti_mspm0.cfg", "-c", "init", "-c", "reset run", "-c", "shutdown"]
        subprocess.run(cmd, capture_output=True)
        buf, t0 = b"", time.time()
        while time.time() - t0 < limit:
            if select.select([fd], [], [], 0.5)[0]:
                buf += os.read(fd, 4096)
            if b"BENCH DONE" in buf[max(buf.rfind(b"BENCH START"), 0):] and b"BENCH START" in buf:
                break
        os.close(fd)
        text = buf.decode(errors="replace").replace("\r", "")
        i = text.rfind("BENCH START"); text = text[i:] if i >= 0 else text
        Path(f"{prefix}.run{k}.txt").write_text(text)
        print(f"run {k}:", "done" if "BENCH DONE" in text else "NO BENCH DONE", round(time.time() - t0, 1), "s", text.count("\nR,"), "rows", flush=True)


main()
