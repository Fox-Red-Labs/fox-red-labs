# wolfSSL (wolfCrypt)

- Upstream: https://github.com/wolfSSL/wolfssl
- Tag: `v5.9.4-stable`, commit `3c5eead44904df64e6a5a1f4ebdce377d35a849a` (also in `PINNED.txt`)
- License: GPL-3.0-or-later, or a commercial license from wolfSSL Inc. (`COPYING`, `LICENSING`, the file headers)
- Get the source: `fetch.sh` clones it into `upstream/` (git-ignored). `ports/wolfssl-mspm33/build.sh` builds from there
- A trimmed copy of `wolfcrypt/` and `wolfssl/`, where a clone has one, is used first. Its files match the pinned commit
- No upstream file is changed
