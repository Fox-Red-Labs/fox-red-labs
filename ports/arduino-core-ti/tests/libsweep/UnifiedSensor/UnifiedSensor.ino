// Adafruit Unified Sensor alone: a minimal sensor class and the event struct (the library's own example needs an ADXL343).
#include <Adafruit_Sensor.h>
class Fake : public Adafruit_Sensor {
 public:
  bool getEvent(sensors_event_t *e) { memset(e, 0, sizeof *e); e->type = SENSOR_TYPE_AMBIENT_TEMPERATURE; e->temperature = 21.5f; return true; }
  void getSensor(sensor_t *s) { memset(s, 0, sizeof *s); strncpy(s->name, "fake", sizeof(s->name) - 1); s->type = SENSOR_TYPE_AMBIENT_TEMPERATURE; }
};
Fake f;
void setup() { Serial.begin(115200); }
void loop() { sensors_event_t e; f.getEvent(&e); Serial.println(e.temperature); delay(1000); }
