"""Small serial helper for the ThreadX test image: one-letter commands, bytes sent 3 ms apart (the UART FIFO holds 4)."""
import re, time, serial
BAUD = 921600
class Board:
    def __init__(self, port):
        self.s = serial.Serial(port, BAUD, timeout=0.05); self.s.reset_input_buffer()
    def cmd(self, c, n=None, timeout=10.0, log=None):
        self.s.reset_input_buffer()
        line = c + (str(n) if n is not None else "") + "\n"
        for b in line.encode():
            self.s.write(bytes([b])); self.s.flush(); time.sleep(0.003)
        buf = b""; t0 = time.perf_counter()
        while f"#DONE {c}\n".encode() not in buf:
            buf += self.s.read(max(1, self.s.in_waiting))
            if time.perf_counter() - t0 > timeout: break
        text = buf.decode(errors="replace")
        if log is not None: log.write(f"> {line.strip()}\n{text}")
        return text
def fields(line):
    return {k: int(v) for k, v in re.findall(r"(\w+)=(\d+)", line)}
