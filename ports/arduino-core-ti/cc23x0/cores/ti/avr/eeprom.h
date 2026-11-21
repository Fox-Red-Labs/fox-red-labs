/* <avr/eeprom.h> over the core's flash EEPROM (EEPROM.h). Addresses are byte offsets, as on an AVR. */
#ifndef AVR_EEPROM_COMPAT_H
#define AVR_EEPROM_COMPAT_H
#include <Arduino.h>
#include <EEPROM.h>
#define EEMEM
static inline uint8_t  eeprom_read_byte(const uint8_t *a)  { return EEPROM.read((int)(uintptr_t)a); }
static inline void     eeprom_write_byte(uint8_t *a, uint8_t v) { EEPROM.write((int)(uintptr_t)a, v); }
static inline void     eeprom_update_byte(uint8_t *a, uint8_t v) { EEPROM.update((int)(uintptr_t)a, v); }
static inline uint16_t eeprom_read_word(const uint16_t *a) { uint16_t v; EEPROM.get((int)(uintptr_t)a, v); return v; }
static inline void     eeprom_write_word(uint16_t *a, uint16_t v) { EEPROM.put((int)(uintptr_t)a, v); }
static inline void     eeprom_update_word(uint16_t *a, uint16_t v) { EEPROM.put((int)(uintptr_t)a, v); }
static inline void     eeprom_read_block(void *d, const void *a, size_t n) { uint8_t *p = (uint8_t *)d; for (size_t i = 0; i < n; i++) p[i] = EEPROM.read((int)(uintptr_t)a + i); }
static inline void     eeprom_write_block(const void *s, void *a, size_t n) { EEPROM.putBytes((int)(uintptr_t)a, (const uint8_t *)s, n); }
static inline void     eeprom_update_block(const void *s, void *a, size_t n) { EEPROM.putBytes((int)(uintptr_t)a, (const uint8_t *)s, n); }
#endif
