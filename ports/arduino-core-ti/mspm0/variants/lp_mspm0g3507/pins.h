/* Core-private: pin number -> port, mask, IOMUX index and peripheral functions. Not Arduino API. */
#ifndef PINS_H
#define PINS_H
#include <stdint.h>
#include <ti/devices/msp/msp.h>
#include <ti/driverlib/driverlib.h>
#include "variant.h"

extern "C" void core_bad_pin(uint32_t pin);   /* stops at a breakpoint */
extern "C" void core_unsupported(const char *what);

static inline GPIO_Regs *pin_port(uint32_t pin) { return pin < 32 ? GPIOA : GPIOB; }
static inline uint32_t pin_mask(uint32_t pin) { return 1UL << (pin & 31); }
uint32_t pin_iomux(uint32_t pin);   /* IOMUX_PINCMn index (0 based) */

/* ADC0 channel of a pin, or -1 */
int pin_adc_channel(uint32_t pin);

/* PWM: the timer's capture-compare output on a pin */
struct PwmPin { GPTIMER_Regs *timer; uint8_t cc; uint8_t pf; };
bool pin_pwm(uint32_t pin, PwmPin *out);
#endif
