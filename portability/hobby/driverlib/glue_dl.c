/* SPDX-License-Identifier: BSD-3-Clause
 * Copyright (c) 2026 Fox Red Labs. All rights reserved. BSD-3-Clause, see portability/hobby/LICENSE.
 *
 * Hobby builds, DriverLib glue for the MSPM0 LaunchPad kits (G3519, G3507, L1306): implements common/hobby.h on TI
 * DriverLib, bare metal, no RTOS. Pin names come from the SysConfig file of the build and board, through the
 * generated boards/<id>/hobby_pins.h.
 */
#include "ti_msp_dl_config.h"
#include "hobby_pins.h"
#include "hobby.h"

typedef struct {
    GPIO_Regs *port;
    uint32_t pin;
} hb_gpio_t;

#define GP(s) [HB_##s] = { HB_PORT_##s, HB_PIN_##s },
static const hb_gpio_t gpio_tab[HB_N] = {
#ifdef HB_HAS_BTN_A
    GP(BTN_A)
#endif
#ifdef HB_HAS_BTN_B
    GP(BTN_B)
#endif
#ifdef HB_HAS_LED_RED
    GP(LED_RED)
#endif
#ifdef HB_HAS_LED_YEL
    GP(LED_YEL)
#endif
#ifdef HB_HAS_LED_GRN
    GP(LED_GRN)
#endif
#ifdef HB_HAS_TRIG
    GP(TRIG)
#endif
#ifdef HB_HAS_ECHO
    GP(ECHO)
#endif
#ifdef HB_HAS_DHT
    GP(DHT)
#endif
#ifdef HB_HAS_SCL
    GP(SCL)
#endif
#ifdef HB_HAS_SDA
    GP(SDA)
#endif
#ifdef HB_HAS_PIR
    GP(PIR)
#endif
#ifdef HB_HAS_TM_CLK
    GP(TM_CLK)
#endif
#ifdef HB_HAS_TM_DIO
    GP(TM_DIO)
#endif
};

typedef struct {
    GPTIMER_Regs *timer;
    DL_TIMER_CC_INDEX idx;
    uint32_t ticks_per_us;
} hb_pwm_t;

#define PW(s) [HB_##s] = { (GPTIMER_Regs *) HB_PWM_INST_##s, HB_PWM_IDX_##s, HB_PWM_CLK_##s / 1000000u },
static const hb_pwm_t pwm_tab[HB_N] = {
#ifdef HB_HAS_LED
    PW(LED)
#endif
#ifdef HB_HAS_BUZZ
    PW(BUZZ)
#endif
#ifdef HB_HAS_SERVO1
    PW(SERVO1)
#endif
#ifdef HB_HAS_SERVO2
    PW(SERVO2)
#endif
};

/* Time: SysTick runs free at the CPU clock (24-bit, no interrupt). hb_us folds its elapsed counts into a 32-bit
 * microsecond count each call, so it must be called more often than every 0.5 s (16.7 M counts at 32 MHz). */
#define CYC_PER_US (CPUCLK_FREQ / 1000000u)
static uint32_t last_val, us_acc, cyc_rem;

uint32_t hb_us(void)
{
    uint32_t now = SysTick->VAL & 0xFFFFFFu;
    uint32_t d = (last_val - now) & 0xFFFFFFu;
    last_val = now;
    cyc_rem += d;
    us_acc += cyc_rem / CYC_PER_US;
    cyc_rem %= CYC_PER_US;
    return us_acc;
}

uint32_t hb_ms(void)
{
    return hb_us() / 1000u; /* wraps every 71 minutes; differences across the wrap are off by under 1 ms */
}

void hb_delay_us(uint32_t us)
{
    uint32_t t0 = hb_us();
    while ((uint32_t) (hb_us() - t0) < us) {
    }
}

void hb_delay_ms(uint32_t ms)
{
    while (ms--) {
        hb_delay_us(1000u);
    }
}

void hb_out(hb_sig_t s, int level)
{
    if (level) {
        DL_GPIO_setPins(gpio_tab[s].port, gpio_tab[s].pin);
    } else {
        DL_GPIO_clearPins(gpio_tab[s].port, gpio_tab[s].pin);
    }
}

int hb_in(hb_sig_t s)
{
    return DL_GPIO_readPins(gpio_tab[s].port, gpio_tab[s].pin) != 0;
}

void hb_od(hb_sig_t s, int level)
{
    if (level) {
        DL_GPIO_disableOutput(gpio_tab[s].port, gpio_tab[s].pin);
    } else {
        DL_GPIO_clearPins(gpio_tab[s].port, gpio_tab[s].pin);
        DL_GPIO_enableOutput(gpio_tab[s].port, gpio_tab[s].pin);
    }
}

#if defined(HB_HAS_POT1) || defined(HB_HAS_POT2)
uint16_t hb_adc(hb_sig_t pot)
{
    DL_ADC12_startConversion(ADC12_0_INST);
    while (DL_ADC12_getStatus(ADC12_0_INST) == DL_ADC12_STATUS_CONVERSION_ACTIVE) {
    }
#if defined(HB_HAS_POT1) && defined(HB_HAS_POT2)
    uint16_t v = DL_ADC12_getMemResult(ADC12_0_INST, pot == HB_POT2 ? DL_ADC12_MEM_IDX_1 : DL_ADC12_MEM_IDX_0);
#else
    (void) pot;
    uint16_t v = DL_ADC12_getMemResult(ADC12_0_INST, DL_ADC12_MEM_IDX_0);
#endif
    DL_ADC12_enableConversions(ADC12_0_INST);
    return v;
}
#endif

void hb_pwm(hb_sig_t s, uint32_t period_us, uint32_t high_us)
{
    const hb_pwm_t *p = &pwm_tab[s];
    uint32_t ticks = period_us * p->ticks_per_us, high = high_us * p->ticks_per_us;
    if (high > ticks) {
        high = ticks;
    }
    DL_Timer_setLoadValue(p->timer, ticks);
    DL_Timer_setCaptureCompareValue(p->timer, ticks - high, p->idx);
    DL_Timer_overrideCCPOut(p->timer, high ? DL_TIMER_FORCE_OUT_DISABLED : DL_TIMER_FORCE_OUT_LOW, DL_TIMER_FORCE_CMPL_OUT_DISABLED, p->idx);
    DL_Timer_startCounter(p->timer);
}

void hb_pwm_off(hb_sig_t s)
{
    const hb_pwm_t *p = &pwm_tab[s];
    DL_Timer_overrideCCPOut(p->timer, DL_TIMER_FORCE_OUT_LOW, DL_TIMER_FORCE_CMPL_OUT_DISABLED, p->idx);
}

void hb_puts(const char *s)
{
    while (*s) {
        DL_UART_Main_transmitDataBlocking(UART_0_INST, (uint8_t) *s++);
    }
}

void hb_init(void)
{
    SYSCFG_DL_init();
    SysTick->LOAD = 0xFFFFFFu;
    SysTick->VAL = 0;
    SysTick->CTRL = SysTick_CTRL_CLKSOURCE_Msk | SysTick_CTRL_ENABLE_Msk;
    last_val = SysTick->VAL & 0xFFFFFFu;
#if defined(HB_HAS_POT1) || defined(HB_HAS_POT2)
    hb_delay_ms(1);
#endif
}

int main(void)
{
    hb_init();
    app_run();
    for (;;) {
    }
}
