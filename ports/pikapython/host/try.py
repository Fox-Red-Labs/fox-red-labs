import serial,sys,time
s=serial.Serial('/dev/cu.usbmodem<probe serial>1',921600,timeout=0.2)
s.reset_input_buffer()
for t in sys.argv[1:]:
    s.write(t.encode()+b"\n"); time.sleep(2.5)
    print(repr(s.read(4000).decode('latin1')))
