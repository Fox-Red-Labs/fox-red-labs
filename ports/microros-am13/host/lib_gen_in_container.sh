#!/bin/bash
# Changed copy of library_generation.sh from micro_ros_stm32cubemx_utils (jazzy, commit a5b2127495ae), Apache-2.0,
# licence text in third-party/micro-ros-stm32cubemx-utils/LICENSE. Changed: no CFLAGS prompt, fixed Cortex-M33 CFLAGS, paths for this port.
# Runs INSIDE microros/micro_ros_static_library_builder:jazzy. Mounted: /project = work folder holding library_generation/{toolchain.cmake,colcon.meta}.
# Builds libmicroros.a for Cortex-M33 (hard float) with arm-none-eabi-gcc, same steps as the upstream library_generation.sh without its prompt.
set -e
export BASE_PATH=/project
apt-get update -qq && apt-get install -y -qq gcc-arm-none-eabi rsync >/dev/null
cd /uros_ws
source /opt/ros/$ROS_DISTRO/setup.bash
source install/local_setup.bash
ros2 run micro_ros_setup create_firmware_ws.sh generate_lib
pushd firmware/mcu_ws >/dev/null
  git clone -q -b jazzy https://github.com/ros2/geometry2 && cp -R geometry2/tf2_msgs ros2/tf2_msgs && rm -rf geometry2
popd >/dev/null
export RET_CFLAGS="-mcpu=cortex-m33 -mthumb -mfpu=fpv5-sp-d16 -mfloat-abi=hard -Os -ffunction-sections -fdata-sections"
export TOOLCHAIN_PREFIX=/usr/bin/arm-none-eabi-
ros2 run micro_ros_setup build_firmware.sh $BASE_PATH/library_generation/toolchain.cmake $BASE_PATH/library_generation/colcon.meta
find firmware/build/include/ -name "*.c" -delete
rm -rf $BASE_PATH/libmicroros; mkdir -p $BASE_PATH/libmicroros/microros_include
cp -R firmware/build/include/* $BASE_PATH/libmicroros/microros_include/
cp firmware/build/libmicroros.a $BASE_PATH/libmicroros/libmicroros.a
pushd firmware/mcu_ws >/dev/null
  PK=$(colcon list | awk '{print $1}')
popd >/dev/null
for var in $PK; do
  if [ -d "$BASE_PATH/libmicroros/microros_include/${var}/${var}" ]; then
    rsync -r $BASE_PATH/libmicroros/microros_include/${var}/${var}/* $BASE_PATH/libmicroros/microros_include/${var}
    rm -rf $BASE_PATH/libmicroros/microros_include/${var}/${var}
  fi
done
cd firmware; : > $BASE_PATH/libmicroros/built_packages
for f in $(find $(pwd) -name .git -type d); do pushd $f >/dev/null; echo $(git config --get remote.origin.url) $(git rev-parse HEAD) >> $BASE_PATH/libmicroros/built_packages; popd >/dev/null; done
arm-none-eabi-gcc --version | head -1 > $BASE_PATH/libmicroros/toolchain.txt
chmod -R a+rwX $BASE_PATH/libmicroros
echo LIBGEN_DONE
