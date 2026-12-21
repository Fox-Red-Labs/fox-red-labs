// Sends back every byte received on a software serial port at 9600 baud, 8N1. Receive on RX_PIN, send on TX_PIN.
#include <SoftwareSerial.h>

const int RX_PIN = 2;
const int TX_PIN = 3;
SoftwareSerial port(RX_PIN, TX_PIN);

void setup() {
  port.begin(9600);
  port.println("echo ready");
}

void loop() {
  if (port.available()) {
    port.write(port.read());
  }
}
