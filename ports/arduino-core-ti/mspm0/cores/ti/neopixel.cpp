/* WS2812 output for Adafruit_NeoPixel on the LP-MSPM0G3507.
 *
 * Adafruit_NeoPixel has timing code for the cores it knows and nothing for this one; its ARM branch ends silently.
 * The one hook it offers an unknown core is the external function psoc6_show() (called from show() when
 * ARDUINO_ARCH_PSOC6 is defined; Arduino.h defines it). This file is that function. The library stays unmodified.
 *
 * Waveform: every LED bit is three slots of NEO_SLOT_CYCLES core cycles (14 = 0.4375 us at 32 MHz): high, then
 * the bit (1 high, 0 low), then low. That is the bit pattern 110 / 100 of portability/holiday-lights/hl_ws2812.c
 * (hl_ws2812_encode); tests/neopixel/run_host_test.sh checks the byte encoder (neopixel_encode.h) against it.
 *   - Default, any pin (PB8 included): the CPU writes the three slots to the pin's GPIO set and clear registers.
 *     Bench 2026-11-13: 42.2 core cycles per LED bit against 42 designed (logs/g3507-neopixel-timing.log).
 *   - NEO_USE_SPI, PB8 only: SPI1 sends the encoded bytes. Off by default: on the bench the SPI1 controller
 *     spent about 133 core cycles per byte against 112 for the bits (seen, no log saved), so a gap of about 21 cycles (0.66 us) opens
 *     between bytes, and a gap inside a 110 pattern would stretch a pulse. Not checked on the pin.
 * 400 kHz strips are not supported and stop at a breakpoint (core_unsupported), not a silent no-op.
 * Interrupts stay off for the frame (the library does that); a frame over 1 ms loses SysTick ticks, as on an Uno. */
#include "Arduino.h"
#include "SPI.h"
#include "pins.h"

#ifndef NEO_SLOT_CYCLES
#define NEO_SLOT_CYCLES 14
#endif

#include "neopixel_encode.h"

static inline void spi_put(uint8_t b)
{
  while (DL_SPI_isTXFIFOFull(SPI1)) { while (!DL_SPI_isRXFIFOEmpty(SPI1)) (void)DL_SPI_receiveData8(SPI1); }
  DL_SPI_transmitData8(SPI1, b);
  while (!DL_SPI_isRXFIFOEmpty(SPI1)) (void)DL_SPI_receiveData8(SPI1);
}

#ifdef NEO_USE_SPI
static void show_spi(const uint8_t *px, uint32_t n)
{
  SPI.beginTransaction(SPISettings(2300000, MSBFIRST, SPI_MODE0));   /* divider 6: 32 MHz / 14 = 2.2857 MHz */
  while (!DL_SPI_isRXFIFOEmpty(SPI1)) (void)DL_SPI_receiveData8(SPI1);
  for (uint32_t i = 0; i < n; i++) {
    uint32_t w = neo_encode_byte(px[i]);
    spi_put((uint8_t)(w >> 16)); spi_put((uint8_t)(w >> 8)); spi_put((uint8_t)w);
  }
  spi_put(0); spi_put(0);                                  /* two zero bytes: the line ends low */
  while (DL_SPI_isBusy(SPI1)) ;
  while (!DL_SPI_isRXFIFOEmpty(SPI1)) (void)DL_SPI_receiveData8(SPI1);
  SPI.endTransaction();
}

#endif

/* Bit-bang: per LED bit three slots. Slot 1 sets the pin; slot 2 clears it when the bit is 0 (a clear of mask 0
   does nothing, so it needs no branch); slot 3 clears it. Instruction cycles on the Cortex-M0+: str 2, ALU 1,
   taken branch 2; the .rept counts below pad each slot to NEO_SLOT_CYCLES. */
#define NOPS(n) ".rept " #n "\n nop\n .endr\n"
static void show_bitbang(uint8_t pin, const uint8_t *px, uint32_t n)
{
  GPIO_Regs *port = pin_port(pin);
  volatile uint32_t *set = &port->DOUTSET31_0, *clr = &port->DOUTCLR31_0;
  uint32_t mask = pin_mask(pin);
  for (uint32_t i = 0; i < n; i++) {
    uint32_t v = (uint32_t)px[i] << 24, cnt = 8, cm;
    __asm volatile(
      "1:\n"
      " str  %[mask], [%[set]]\n"                  /* slot 1: pin high */
      " lsls %[v], %[v], #1\n"                     /* carry = this bit */
      " sbcs %[cm], %[cm]\n"                       /* 0 if bit=1, else all ones */
      " ands %[cm], %[mask]\n"                     /* clear mask for slot 2: 0 (bit=1) or the pin (bit=0) */
      NOPS(9)
      " str  %[cm], [%[clr]]\n"                    /* slot 2 */
      " subs %[cnt], #1\n"
      NOPS(11)
      " str  %[mask], [%[clr]]\n"                  /* slot 3: pin low */
      NOPS(9)
      " cmp  %[cnt], #0\n"
      " bne  1b\n"
      : [v] "+l"(v), [cnt] "+l"(cnt), [cm] "=&l"(cm)
      : [mask] "l"(mask), [set] "l"(set), [clr] "l"(clr)
      : "cc", "memory");
  }
}

extern "C" void psoc6_show(uint8_t pin, uint8_t *pixels, uint32_t numBytes, boolean is800KHz)
{
  if (!is800KHz) core_unsupported("NeoPixel 400 kHz");
  if (pin >= NUM_DIGITAL_PINS) core_bad_pin(pin);
#ifdef NEO_USE_SPI
  if (pin == PIN_SPI_MOSI) { show_spi(pixels, numBytes); return; }
#endif
  show_bitbang(pin, pixels, numBytes);
}
