/* Serial echo: every byte received on the XDS110 backchannel (115200 8N1) is sent back, and a banner is printed once. */
void setup() {
  Serial.begin(115200);
  Serial.println("echo ready");
}
void loop() {
  while (Serial.available()) {
    Serial.write(Serial.read());
  }
}
