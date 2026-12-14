import io, subprocess, sys, tempfile
from pathlib import Path
import numpy as np
from PIL import Image
exe, imgs = sys.argv[1], Path(sys.argv[2])
def jd(name, opts):
    with tempfile.NamedTemporaryFile(suffix=".raw") as f:
        subprocess.run([exe, "dump", name, str(opts), "2", f.name], check=True, capture_output=True)
        raw = open(f.name, "rb").read()
    hdr, _, body = raw.partition(b"\n"); w, h, bpp = map(int, hdr.split())
    return np.frombuffer(body, dtype=np.uint8).reshape(h, w, bpp)[..., :3].astype(int)
def dj(path, scale):
    args = ["djpeg", "-nosmooth", "-rgb"] + (["-scale", f"1/{scale}"] if scale > 1 else [])
    return np.asarray(Image.open(io.BytesIO(subprocess.run(args + [str(path)], check=True, capture_output=True).stdout)).convert("RGB")).astype(int)
for name in ("tulips", "st_peters", "zebra", "base_160x120", "rst_odd_157x93"):
    r = []
    for n in (1, 2, 8):
        d = np.abs(jd(name, 0 if n == 1 else n) - dj(imgs / f"{name}.jpg", n)); r.append("1/%d max %d mean %.2f (>8: %d px)" % (n, d.max(), d.mean(), (d > 8).any(-1).sum()))
    print(name, " | ".join(r))
