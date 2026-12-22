#!/bin/sh
# Fetch the two upstream header sets run.sh needs (not kept in the repo): VkFFT 1.3.4 (MIT) and the
# Khronos OpenCL headers v2024.10.24 (Apache-2.0). omp/ is made on the board as README.md describes.
set -e
cd "$(dirname "$0")"
[ -d vkfft ] || git clone -q --depth 1 --branch v1.3.4 https://github.com/DTolm/VkFFT.git vkfft
[ -d cl-headers ] || git clone -q --depth 1 --branch v2024.10.24 https://github.com/KhronosGroup/OpenCL-Headers.git cl-headers
echo "deps ready: vkfft/ cl-headers/"
