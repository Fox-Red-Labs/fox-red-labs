# JPEGDEC (bitbank2/JPEGDEC)

- Upstream: https://github.com/bitbank2/JPEGDEC
- Commit: ff585f2fd2bdc2c5776a368aaae818071e1b60a5 (2026-11-14, "Fixed for multiple buffer overflow potential vulnerabilities"); library.properties version in this folder
- Licence: Apache-2.0 (`LICENSE`, copy of upstream's file; the source headers say the same)
- Kept: the decoder (`src/JPEGDEC.cpp`, `src/JPEGDEC.h`, `src/jpeg.inl`), `README.md`, `perf.png` (the published timings), four test images as C arrays.
- Left out: the Arduino examples, the display helper, the SIMD assembly, the large image sets, the Linux and macOS example folders.
- Source files are unmodified.
