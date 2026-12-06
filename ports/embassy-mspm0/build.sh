#!/bin/bash
# Build the Embassy line-protocol program for the LP-MSPM0C1104 and print its size.
# Rust and its build output live outside the repository: set RUST_ROOT to a folder with room (about 2 GB).
# One-time install (the README, "Install"): rustup, minimal profile, thumbv6m-none-eabi target, --no-modify-path,
# with RUSTUP_HOME and CARGO_HOME under RUST_ROOT. In short: rustup target add thumbv6m-none-eabi (any other rustup location also works).
# TIARMSIZE: path of TI Arm Clang's tiarmsize; by default found the way frl finds the compiler (tools/frl/toolpath.py ticlang).
set -e
REPO="$(cd "$(dirname "$0")/../.." && pwd)"
RUST_ROOT=${RUST_ROOT:?set RUST_ROOT to the folder that holds rustup, cargo and target}
export RUSTUP_HOME=$RUST_ROOT/rustup CARGO_HOME=$RUST_ROOT/cargo CARGO_TARGET_DIR=$RUST_ROOT/target/embassy-c1104
export PATH=$CARGO_HOME/bin:$PATH
cd "$(dirname "$0")/c1104"
# .cargo/config.toml sets the thumbv6m-none-eabi target; without it the host build fails on a Mach-O section name.
cargo build --release
IMG=$CARGO_TARGET_DIR/thumbv6m-none-eabi/release/proto
echo "image: $IMG"
TIARMSIZE="${TIARMSIZE:-$(python3 "$REPO/tools/frl/toolpath.py" ticlang --path)/bin/tiarmsize}"
"$TIARMSIZE" "$IMG"
# Upstream examples, unchanged (a clone of embassy at the pinned commit in $EMBASSY):
#   for c in mspm0c1104 mspm0l2228 mspm0g3519; do (cd $EMBASSY/examples/$c && CARGO_TARGET_DIR=$RUST_ROOT/target/up-$c cargo build --release --bins); done
# Flash with OpenOCD (see mspm0c1104/AGENTS.md): reset halt; program <image> verify; reset run
#   probe serial <probe serial>, adapter speed 2500. Run tools/preflight_image.py mspm0c1104 <image> first.
# Check: python3 host/check.py   (needs pyserial; console /dev/cu.usbmodem<probe serial>1)
