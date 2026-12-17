# Klipper, pinned commit (source kept outside the repository)

Klipper, `github.com/Klipper3d/klipper`, `master` at commit `9ef7a5b018ce7e5c35ea1a5f25ffe332d9bf9247` (2026-12-11). Licence: GPL-3.0 (`LICENSE` here is the project's `COPYING`).

The tree is about 20 MB with its libraries and is cloned by script into scratch space, not kept here:

```bash
export KLIPPER=<folder with room for 20 MB>
git clone https://github.com/Klipper3d/klipper.git $KLIPPER
git -C $KLIPPER checkout 9ef7a5b018ce7e5c35ea1a5f25ffe332d9bf9247
```

Only these changes are made to it, all kept in `ports/klipper-mspm0/board/`:

- new folder `src/mspm0/` (the port) and `lib/mspm0/include/` (TI's register headers, BSD 3-clause, unchanged);
- `klipper-kconfig.patch`: two lines in `src/Kconfig` (the `MACH_MSPM0` choice and the `source` line);
- `klippy-macos.patch`: host side, so Klipper's C helper builds on macOS (`klippy/chelper/pyhelper.c` and `serialqueue.c`: Linux-only headers `sys/prctl.h` and `linux/can.h` guarded with `__linux__`).

`ports/klipper-mspm0/build.sh` lays them over the clone.
