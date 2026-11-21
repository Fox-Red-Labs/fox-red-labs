/* EEPROM API in flash. The CC2340R5 has no EEPROM; the last 2 kB flash sector (0x7F800, left out of the linker
   script) holds the bytes, written through TI's NVS driver. A write that changes a byte erases the sector and writes
   it back, so use it for settings, not for logging. Reads go straight to the memory-mapped flash. */
#ifndef EEPROM_H
#define EEPROM_H
#include <Arduino.h>
#include <string.h>

struct EERef {
  EERef(int index) : index(index) {}
  uint8_t operator*() const;
  operator uint8_t() const { return **this; }
  EERef &operator=(const EERef &r) { return *this = *r; }
  EERef &operator=(uint8_t in);
  EERef &update(uint8_t in) { return *this = in; }
  EERef &operator+=(uint8_t in) { return *this = **this + in; }
  EERef &operator-=(uint8_t in) { return *this = **this - in; }
  EERef &operator++() { return *this += 1; }
  EERef &operator--() { return *this -= 1; }
  int index;
};

struct EEPROMClass {
  EERef operator[](const int idx) { return EERef(idx); }
  uint8_t read(int idx) { return EERef(idx); }
  void write(int idx, uint8_t val) { (EERef(idx)) = val; }
  void update(int idx, uint8_t val) { EERef(idx).update(val); }
  uint16_t length() { return EEPROM_SIZE_BYTES; }
  template<typename T> T &get(int idx, T &t) {
    uint8_t *p = (uint8_t *)&t;
    for (unsigned i = 0; i < sizeof(T); i++) p[i] = EERef(idx + i);
    return t;
  }
  template<typename T> const T &put(int idx, const T &t) { putBytes(idx, (const uint8_t *)&t, sizeof(T)); return t; }
  void putBytes(int idx, const uint8_t *data, unsigned n);
};
extern EEPROMClass EEPROM;
#endif
