/* Do the layer's clock-enable calls keep the write that follows them? Results stay in RAM (frl_pwren) for the probe. GPIOB only; no pin is configured or driven. */
#include "stm32g0xx_hal.h"
#include "stm32g0xx_ll_bus.h"

volatile struct { uint32_t magic, mclk, ll, cube, none, waited; } frl_pwren;

static void off(void) { DL_GPIO_reset(GPIOB); delay_cycles(1000); DL_GPIO_disablePower(GPIOB); delay_cycles(1000); }
static uint32_t back(void) { delay_cycles(1000); DL_GPIO_enablePower(GPIOB); delay_cycles(1000); return GPIOB->POLARITY15_0; }
__attribute__((noinline)) static void w_ll(void) { LL_IOP_GRP1_EnableClock(1); GPIOB->POLARITY15_0 = 5u; }
__attribute__((noinline)) static void w_cube(void) { __HAL_RCC_GPIOB_CLK_ENABLE(); GPIOB->POLARITY15_0 = 5u; }
__attribute__((noinline)) static void w_none(void) { GPIOB->POLARITY15_0 = 5u; }
__attribute__((noinline)) static void w_waited(void) { DL_GPIO_enablePower(GPIOB); delay_cycles(1000); GPIOB->POLARITY15_0 = 5u; }

int main(void) {
    SYSCFG_DL_init();
    HAL_Init();
    frl_pwren.mclk = HAL_RCC_GetHCLKFreq();
    off(); w_ll();     frl_pwren.ll = back();
    off(); w_cube();   frl_pwren.cube = back();
    off(); w_none();   frl_pwren.none = back();
    off(); w_waited(); frl_pwren.waited = back();
    frl_pwren.magic = 0x50575231u;
    for (;;) { __asm volatile("nop"); }
}
