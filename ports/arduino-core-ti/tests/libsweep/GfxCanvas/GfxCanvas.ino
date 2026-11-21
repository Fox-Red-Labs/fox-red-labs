// Adafruit GFX Library alone: draw into an in-memory canvas, no display attached.
#include <Adafruit_GFX.h>
GFXcanvas1 canvas(128, 64);
void setup() {
  Serial.begin(115200);
  canvas.fillScreen(0);
  canvas.setTextSize(1);
  canvas.setCursor(0, 0);
  canvas.print(F("hello fox red"));
  canvas.drawCircle(64, 32, 20, 1);
  canvas.drawLine(0, 0, 127, 63, 1);
}
void loop() { Serial.println(canvas.getPixel(64, 12)); delay(1000); }
