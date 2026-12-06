#!/usr/bin/env python3
"""Writes the test images into ports/jpegdec/images/.
Four come straight out of upstream's C arrays (third-party/jpegdec/test_images); four more are made from the tulips picture with
libjpeg-turbo's cjpeg (Homebrew `jpeg-turbo`) so that each decoder path has an image: greyscale, restart markers with an odd size, progressive.
The upstream zebra picture carries an EXIF Artist field and an IPTC block with a photographer's name; both are cut out of the file bytes here (the scan data is untouched). Run once; the images are kept in the repository so the proof does not depend on cjpeg."""
import io, re, subprocess, sys
from pathlib import Path
from PIL import Image
here = Path(__file__).resolve().parent.parent
up = here.parent.parent / "third-party/jpegdec/test_images"
out = here / "images"; out.mkdir(exist_ok=True)
def unpack(name):
    t = (up / f"{name}.h").read_text()
    return bytes(int(x, 16) for x in re.findall(r"0x[0-9a-fA-F]{2}", re.search(r"\{(.*)\}", t, re.S).group(1)))
def strip_metadata(b):
    """Drops every APP1..APP13/APP15 and COM segment from a JPEG byte stream and copies the rest unchanged (no re-encode).
    JFIF (APP0) and Adobe (APP14, it sets the colour transform) stay: the decoder reads them."""
    assert b[:2] == b"\xff\xd8"; o = bytearray(b[:2]); i = 2
    while True:
        assert b[i] == 0xFF; m = b[i + 1]; n = int.from_bytes(b[i + 2:i + 4], "big")
        if m == 0xDA: o += b[i:]; return bytes(o)             # start of scan: everything after is entropy-coded data
        if not (0xE1 <= m <= 0xED or m == 0xEF or m == 0xFE): o += b[i:i + 2 + n]
        i += 2 + n
for n in ("tulips", "st_peters", "zebra", "thumb_test"):
    data = unpack(n)
    if n != "thumb_test":                                     # thumb_test keeps its EXIF block: the EXIF-thumbnail check reads it (camera make and model, no name, no GPS)
        data = strip_metadata(data)
    (out / f"{n}.jpg").write_bytes(data)
src = Image.open(io.BytesIO(unpack("tulips"))).convert("RGB")
def cjpeg(name, img, *args):
    ppm = io.BytesIO(); img.save(ppm, "PPM")
    data = subprocess.run(["cjpeg", "-quality", "75", *args], input=ppm.getvalue(), capture_output=True, check=True).stdout
    (out / f"{name}.jpg").write_bytes(data)
crop = src.crop((200, 100, 360, 220))                      # 160 x 120
cjpeg("grey_160x120", crop, "-grayscale")
cjpeg("rst_odd_157x93", src.crop((300, 200, 457, 293)), "-sample", "2x2", "-restart", "7B")   # odd size, a restart marker every 7 MCUs (not aligned to a row)
cjpeg("prog_160x120", crop, "-progressive", "-sample", "2x2")
cjpeg("base_160x120", crop, "-sample", "2x2")              # small baseline colour image for quick checks
