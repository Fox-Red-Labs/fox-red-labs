#!/usr/bin/env python3
"""Proof that the image a run flashes is the image the build just made.
  image_proof.py stamp <image.out> [--since EPOCH]   after a build: write <image>.build (sha256, size, time); fail when the image is missing, empty or older than EPOCH
  image_proof.py check <image.out>                   before a flash: fail unless <image>.build exists and its sha256 matches the file now; prints the image line for the run's .flash log
  image_proof.py loads <image.out> <flash-log>       after a DSLite flash: fail unless the sizes it reports loading equal the image's LOAD segments
The frl flash path already reads the flash back and compares it with the image it was given; this ties that image to the build."""
import hashlib, os, re, subprocess, sys, time
from pathlib import Path

def sha(p):
    h = hashlib.sha256()
    with open(p, "rb") as f:
        for b in iter(lambda: f.read(1 << 20), b""): h.update(b)
    return h.hexdigest()

def die(msg):
    print("IMAGE PROOF FAILED: " + msg, file=sys.stderr); sys.exit(2)

def load_sizes(img):
    repo = Path(__file__).resolve().parents[3]
    cc = subprocess.run([sys.executable, str(repo / "tools/frl/toolpath.py"), "ticlang"], capture_output=True, text=True).stdout.strip()
    ra = os.path.join(os.path.dirname(cc), "tiarmreadelf")
    r = subprocess.run([ra, "-l", img], capture_output=True, text=True)
    if r.returncode: die("tiarmreadelf failed on " + img)
    return sorted(int(m, 16) for m in re.findall(r"LOAD\s+0x\w+\s+0x\w+\s+0x\w+\s+(0x\w+)", r.stdout) if int(m, 16))

def main():
    if len(sys.argv) < 3: die("usage: image_proof.py stamp|check|loads <image.out> ...")
    cmd, img = sys.argv[1], sys.argv[2]
    stamp = img + ".build"
    if cmd == "stamp":
        if not os.path.isfile(img) or os.path.getsize(img) == 0: die(f"{img} was not built")
        if "--since" in sys.argv and os.path.getmtime(img) < float(sys.argv[sys.argv.index("--since") + 1]) - 1: die(f"{img} is older than this build (an old image survived a failed build)")
        open(stamp, "w").write(f"sha256 {sha(img)}\nsize {os.path.getsize(img)}\nloads {' '.join(map(str, load_sizes(img)))}\nbuilt {time.strftime('%Y-%m-%d %H:%M:%S')}\n")
    elif cmd == "check":
        if not os.path.isfile(img): die(f"{img} does not exist (the build failed or did not run)")
        if not os.path.isfile(stamp) and not os.environ.get("ALLOW_UNSTAMPED"): die(f"{img} has no build stamp: build it with build.sh or the runner's build stage (ALLOW_UNSTAMPED=1 to flash an image built another way)")
        h = sha(img)
        if os.path.isfile(stamp):
            want = re.search(r"^sha256 (\w+)", open(stamp).read(), re.M).group(1)
            if want != h: die(f"{img} changed after its build (stamp {want[:12]}, file {h[:12]})")
        print(f"image {os.path.basename(img)} sha256 {h[:16]} size {os.path.getsize(img)} ({'stamped by its build' if os.path.isfile(stamp) else 'UNSTAMPED'})")
    elif cmd == "loads":
        got = sorted(set(int(x) for x in re.findall(r"PT_LOAD\[\d+\]: \d+ of (\d+) at", open(sys.argv[3], errors="replace").read()) if int(x)))
        want = sorted(set(load_sizes(img)))
        if got != want: die(f"the debugger loaded segments of {got} bytes, the image has {want}")
        print(f"loaded sizes {got} match the image")
    else: die("unknown command " + cmd)

main()
