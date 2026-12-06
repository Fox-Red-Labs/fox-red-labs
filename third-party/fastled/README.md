# FastLED (upstream copy)

- Project: https://github.com/FastLED/FastLED
- Release: 3.10.9
- Commit: dfbe01557ab6d30d0c351fd2838208048cded812
- Licence: MIT (the `LICENSE` file is kept)

What is kept: `src/` (the library), `examples/Blink`, `examples/ColorPalette`, `examples/Cylon`,
`examples/DemoReel100`, `library.properties` and `LICENSE`.

What is dropped, because the build for this repo does not use it: the `src/platforms/wasm/compiler/`
folder, the other examples, the tests, the docs and the git history.

If this folder holds only this README and `LICENSE`, `ports/fastled/build.sh stage` fetches the commit above
into `third-party/fastled/upstream/` and drops the same folder, which gives the same tree.

The tree is unchanged upstream source. The changes for the LP-MSPM0G3507 live in
`ports/fastled/board/` (a patch and an overlay) and are applied to a copy at build time by
`ports/fastled/build.sh`.
