/* Arduino's stock Blink, unchanged except the comment. LED_BUILTIN is the green LED (DIO15) on the LP-EM-CC2340R5. */
void setup() {
  pinMode(LED_BUILTIN, OUTPUT);
}
void loop() {
  digitalWrite(LED_BUILTIN, HIGH);
  delay(1000);
  digitalWrite(LED_BUILTIN, LOW);
  delay(1000);
}
