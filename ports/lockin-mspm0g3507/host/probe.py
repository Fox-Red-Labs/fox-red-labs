import serial, sys, time
s = serial.Serial('/dev/cu.usbmodem%s1' % sys.argv[1], 115200, timeout=1)
def cmd(c, wait=0.3):
    s.reset_input_buffer(); s.write((c + '\n').encode()); time.sleep(wait); return s.read(4000).decode()
for c in sys.argv[2:]:
    print('>', c); print(cmd(c, 0.3 if not c.startswith('M') else 0.6))
