/* st_pinmap.h for test/enc_check.c on the LP-MSPM0G3507: one timer route, ST TIM3 is TIMG8 (a quadrature timer) with CCP0 on PA29 and CCP1 on PA30. Written by hand for the test;
 * no ST pin is moved and no UART, I2C, SPI or ADC route exists, so those names keep the layer's own. Used with -DFR_ST_PINMAP -I<this folder>. */
#ifndef FR_ST_PINMAP_H
#define FR_ST_PINMAP_H
#include <stdint.h>
#define FR_ST_TIM_ROUTES 1
typedef struct { uint32_t base; uint8_t irq, cm[4], cc[4], pin[4]; uint32_t pf[4]; } fr_st_tim_route_t;
#undef TIM3
#define TIM3 ((TIM_TypeDef *)TIMG8_BASE)
#ifdef TIM3_IRQn
#undef TIM3_IRQn
#define TIM3_IRQn TIMG8_INT_IRQn
#endif
static const fr_st_tim_route_t fr_st_tim_routes[] = {
  {TIMG8_BASE, TIMG8_INT_IRQn, {IOMUX_PINCM4, IOMUX_PINCM5, 0xFF, 0xFF}, {0, 1, 0xFF, 0xFF}, {29, 30, 0xFF, 0xFF}, {IOMUX_PINCM4_PF_TIMG8_CCP0, IOMUX_PINCM5_PF_TIMG8_CCP1, 0, 0}},   /* TIM3 -> TIMG8: CH1 PA29 (CCP0), CH2 PA30 (CCP1) */
  {0, 0, {0, 0, 0, 0}, {0, 0, 0, 0}, {0, 0, 0, 0}, {0, 0, 0, 0}}
};
/* TIMG8's interrupt handler is the LPTIM1 one in stm32_hal_more.c: the layer does not add one */
#define FR_ST_TIM_VECTORS(X)
#define fr_st_remap1(port, mask) (0)
#define fr_st_init_split(port, in) (0)
#endif
