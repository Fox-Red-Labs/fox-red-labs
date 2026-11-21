/* WS2812 byte encoder shared by neopixel.cpp and the host test. 8 LED bits become 24 SPI bits (3 bytes): a 1 is
   110, a 0 is 100, as in portability/holiday-lights/hl_ws2812.c. */
#ifndef NEOPIXEL_ENCODE_H
#define NEOPIXEL_ENCODE_H
#include <stdint.h>
static inline uint32_t neo_encode_byte(uint8_t v)
{
  uint32_t bits = 0;
  for (int b = 7; b >= 0; b--) bits = (bits << 3) | (((v >> b) & 1u) ? 6u : 4u);
  return bits;
}
#endif
