#!/bin/bash
# build_lib.sh [ssh host]: build libmicroros.a (micro-ROS Jazzy, rclc, Cortex-M33 hard float, -Os, arm-none-eabi-gcc 13.2 inside the micro-ROS builder image) into out/lib/libmicroros.
# With no argument it runs Docker on this machine; with a host name it copies the inputs there with scp, runs Docker there and copies the result back (this port used a second Mac,
# because a Docker Desktop bind mount hung on the first Mac). No bind mount from an external drive. Takes about 4 minutes on 10 cores and needs the network (the image clones the micro-ROS repositories at the Jazzy branches; the commits it built are in logs/built_packages.txt).
# Needs: docker; the pinned third-party/micro-ros-stm32cubemx-utils (toolchain.cmake); host/library_generation/colcon.meta (the port's edited copy, see logs/colcon-meta.diff).
set -eu
HERE="$(cd "$(dirname "$0")" && pwd)"; PORT="$(dirname "$HERE")"; REPO="$(cd "$PORT/../.." && pwd)"; H="${1:-}"
S="$(mktemp -d)"; mkdir -p "$S/library_generation"
cp "$REPO/third-party/micro-ros-stm32cubemx-utils/library_generation/toolchain.cmake" "$HERE/library_generation/colcon.meta" "$S/library_generation/"; cp "$HERE/lib_gen_in_container.sh" "$S/"
IMG=microros/micro_ros_static_library_builder:jazzy
if [ -z "$H" ]; then
  docker run --rm -v "$S:/project" --entrypoint bash $IMG /project/lib_gen_in_container.sh > "$PORT/logs/lib-build.txt" 2>&1
  mkdir -p "$PORT/out/lib"; rm -rf "$PORT/out/lib/libmicroros"; cp -R "$S/libmicroros" "$PORT/out/lib/"
else
  ssh "$H" 'rm -rf microros-work; mkdir microros-work'; scp -q -r "$S/library_generation" "$S/lib_gen_in_container.sh" "$H:microros-work/"
  ssh "$H" "export PATH=\$PATH:/usr/local/bin; cd microros-work && docker run --rm -v \$PWD:/project --entrypoint bash $IMG /project/lib_gen_in_container.sh" > "$PORT/logs/lib-build.txt" 2>&1
  mkdir -p "$PORT/out/lib"; rm -rf "$PORT/out/lib/libmicroros"; scp -q -r "$H:microros-work/libmicroros" "$PORT/out/lib/"
fi
tail -1 "$PORT/logs/lib-build.txt"; rm -rf "$S"
