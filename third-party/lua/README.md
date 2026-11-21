# Lua 5.4.9 (upstream, unchanged)

The Lua scripting language from lua.org, release 5.4.9, MIT license (`LICENSE`).

| Field | Value |
|---|---|
| Source | https://www.lua.org/ftp/lua-5.4.9.tar.gz (listed on https://www.lua.org/ftp/ with date 2026-08-10, 373,429 bytes) |
| SHA-256 of the tarball | `2335b6c582a52654f94612bf10d2f4672805d05329aa6568b1d8cd9e5c6fb8e6` |
| Fetched | 2026-11-14 |
| Copied | `src/` from the tarball, every file as shipped (hashes of the .c and .h files in `SHA256SUMS`); upstream's top-level `README` as `UPSTREAM-README` |
| Not copied | `doc/`, upstream's top-level `Makefile` |

## Changes to upstream

None. The port in `ports/lua/` configures Lua with compiler flags and one force-included header (`ports/lua/board/frl_lua.h`) that the upstream headers already allow: `lua_writestring`, `lua_writeline`, `lua_writestringerror`, `lua_getlocaledecpoint` and `luai_makeseed`. `lua.c` and `luac.c` are not built.
