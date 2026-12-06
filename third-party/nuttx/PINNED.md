# Apache NuttX, pinned

Only this note is kept here. The source is fetched by `ports/nuttx-am243/build.sh` into a scratch folder and is not stored in the repository.

| Part | Repository | Tag | Commit | Licence |
|---|---|---|---|---|
| Operating system | https://github.com/apache/nuttx | `nuttx-13.1.1` | `4268617f28ad0ed7e900a081ea1b33c9347458b3` | Apache-2.0 (`LICENSE` in the repository root, with `NOTICE`) |
| Applications (NuttShell, ostest) | https://github.com/apache/nuttx-apps | `nuttx-13.1.1` | `3c772ea35b9245972e18999828f7b533e6fc57cc` | Apache-2.0 (`LICENSE` in the repository root, with `NOTICE`) |

The tags are annotated; the commits above are what they point at. Checked 2026-12-05 from the repositories' own `LICENSE` files. The port's additions (`ports/nuttx-am243/overlay/`) are under the same licence.
