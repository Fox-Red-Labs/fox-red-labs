# WAMR 2.4.6, the WebAssembly Micro Runtime (upstream, unchanged)

A WebAssembly runtime from the Bytecode Alliance: interpreters, an ahead-of-time compiler and a JIT. License Apache-2.0 with the LLVM exception (`LICENSE`).

| Field | Value |
|---|---|
| Source | https://github.com/bytecodealliance/wasm-micro-runtime, tag `WAMR-2.4.6` |
| Commit | `0fa421193212b3fb45c7f59ec53662cc2851fcc7` (2026-11-17, "bump version to 2.4.6 (#5210)") |
| Fetched | 2026-12-04, `git clone --depth 1 --branch WAMR-2.4.6` |
| Kept | `core/config.h`, `core/version.h`, `core/iwasm/{common,interpreter,include,aot,compilation}` (the last two only because `wasm_memory.c` includes their headers; no ahead-of-time code is built), `core/iwasm/libraries/libc-builtin`, `core/shared/{utils,mem-alloc,platform/include,platform/common/math}`, `build-scripts/{config_common,runtime_lib}.cmake` (read for the list of build switches; not run), `LICENSE`, `ATTRIBUTIONS.md` |
| Left out | everything else: `product-mini`, `samples`, `tests`, `wamr-compiler`, `language-bindings`, the other platform folders, `wasi`, threads, `fast-jit`, `doc` |
| Hashes | `SHA256SUMS` lists every file kept |

## Changes to upstream

None. `ports/wamr/` supplies the platform layer and the configuration switches.
