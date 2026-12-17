#!/bin/bash
# run_agent.sh <probe serial> <log file>: serial bridge on the Mac + micro-ROS agent (Jazzy) in a container, then the ROS 2 CLI tools in the same container.
# Docker on the Mac cannot open the Mac's serial device, so serial_bridge.py (Mac) serves the port on TCP and the container's socat makes a pty from it.
# Leaves the container "mr-agent" running; stop with stop_agent.sh. Uses /usr/bin/python3 (has pyserial). No bind mounts (a bind mount hung Docker Desktop here).
HERE="$(cd "$(dirname "$0")" && pwd)"; SER="${1:?probe serial}"; LOG="${2:?log file}"
/usr/bin/python3 -u "$HERE/serial_bridge.py" "/dev/cu.usbmodem${SER}1" 921600 9921 > "$LOG.bridge" 2>&1 &
echo $! > "$LOG.bridge.pid"
docker rm -f mr-agent >/dev/null 2>&1
docker run -d --name mr-agent --add-host=host.docker.internal:host-gateway --entrypoint bash microros/micro-ros-agent:jazzy -c '
 set -e; source /opt/ros/jazzy/setup.bash; source /uros_ws/install/local_setup.bash 2>/dev/null || true
 apt-get update -qq && apt-get install -y -qq socat ros-jazzy-example-interfaces >/dev/null 2>&1
 socat pty,link=/dev/ttyUROS,raw,echo=0 tcp:host.docker.internal:9921 &
 sleep 1
 exec ros2 run micro_ros_agent micro_ros_agent serial --dev /dev/ttyUROS -b 921600 -v4' > "$LOG.cid"
