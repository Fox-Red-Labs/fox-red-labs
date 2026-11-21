/* Arduino's stock Blink, unchanged except the comment. LED_BUILTIN is LED1 (PA0) on the LP-MSPM0G3507. */
void setup() {
  pinMode(LED_BUILTIN, OUTPUT);
}
void loop() {
  digitalWrite(LED_BUILTIN, HIGH);
  delay(1000);
  digitalWrite(LED_BUILTIN, LOW);
  delay(1000);
}
