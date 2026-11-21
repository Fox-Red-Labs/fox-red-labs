/* Prints a counter twice a second on Serial; used to check the backchannel without a reset race. */
int n = 0;
void setup() {
  Serial.begin(115200);
}
void loop() {
  Serial.print("tick ");
  Serial.println(n++);
  delay(500);
}
