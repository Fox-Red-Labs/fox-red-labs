#!/usr/bin/env python3
"""Serial-to-TCP bridge: holds the board's serial port open in this one process and passes bytes both ways to one TCP client.
A Docker container on this Mac cannot open a Mac serial device, so the micro-ROS agent (in a container) reaches the board through this bridge:
the container runs `socat pty,link=/dev/ttyUROS,raw tcp:host.docker.internal:PORT` and the agent opens the pty as a plain serial line.
usage: serial_bridge.py <serial port> [baud=921600] [tcp port=9921] [--log file]
Stops on SIGTERM. Counts bytes each way (printed at exit)."""
import socket, sys, threading, time, signal, serial
dev = sys.argv[1]; baud = int(sys.argv[2]) if len(sys.argv) > 2 else 921600; port = int(sys.argv[3]) if len(sys.argv) > 3 else 9921
ser = serial.Serial(dev, baud, timeout=0.002, write_timeout=2)
srv = socket.socket(); srv.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1); srv.bind(("0.0.0.0", port)); srv.listen(1)
stop = threading.Event(); n_in = n_out = 0
signal.signal(signal.SIGTERM, lambda *a: stop.set()); signal.signal(signal.SIGINT, lambda *a: stop.set())
print(f"bridge: {dev} {baud} baud <-> tcp {port}", flush=True)
srv.settimeout(0.5)
while not stop.is_set():
    try: c, a = srv.accept()
    except socket.timeout: continue
    c.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1); c.settimeout(0.002); print("client", a, flush=True)
    alive = True
    def tcp_to_ser():
        global n_out, alive
        while alive and not stop.is_set():
            try: d = c.recv(4096)
            except socket.timeout: continue
            except OSError: break
            if not d: break
            ser.write(d); n_out += len(d)
        alive = False
    t = threading.Thread(target=tcp_to_ser, daemon=True); t.start()
    while alive and not stop.is_set():
        d = ser.read(4096)
        if d:
            n_in += len(d)
            try: c.sendall(d)
            except OSError: break
    alive = False; c.close(); print("client closed", flush=True)
print(f"bridge exit: board->host {n_in} bytes, host->board {n_out} bytes", flush=True)
