// PubSubClient needs a Client; the core ships none, so a loopback stub stands in for a network.
#include <Arduino.h>
#include <PubSubClient.h>
class NullClient : public Client {
 public:
  int connect(IPAddress, uint16_t) { return 0; }
  int connect(const char *, uint16_t) { return 0; }
  size_t write(uint8_t) { return 1; }
  size_t write(const uint8_t *, size_t n) { return n; }
  int available() { return 0; }
  int read() { return -1; }
  int read(uint8_t *, size_t) { return 0; }
  int peek() { return -1; }
  void flush() {}
  void stop() {}
  uint8_t connected() { return 0; }
  operator bool() { return false; }
};
NullClient nc;
PubSubClient mqtt(nc);
void cb(char *t, byte *p, unsigned int n) {}
void setup() { mqtt.setServer("broker.local", 1883); mqtt.setCallback(cb); }
void loop() { mqtt.connect("fox"); mqtt.loop(); delay(1000); }
