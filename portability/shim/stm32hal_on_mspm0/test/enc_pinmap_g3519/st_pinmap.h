/* st_pinmap.h for test/enc_check.c on the LP-MSPM0G3519: one timer route, ST TIM3 is TIMG9 (a quadrature timer; TIMG8 is the layer's LPTIM1) with CCP0 on PB29 and CCP1 on PB30.
 * Written by hand for the test; no ST pin is moved and no UART, I2C, SPI or ADC route exists. Used with -DFR_ST_PINMAP -I<this folder>. */
#ifndef FR_ST_PINMAP_H
#define FR_ST_PINMAP_H
#include <stdint.h>
#define FR_ST_TIM_ROUTES 1
typedef struct { uint32_t base; uint8_t irq, cm[4], cc[4], pin[4]; uint32_t pf[4]; } fr_st_tim_route_t;
#undef TIM3
#define TIM3 ((TIM_TypeDef *)TIMG9_BASE)
#ifdef TIM3_IRQn
#undef TIM3_IRQn
#define TIM3_IRQn TIMG9_INT_IRQn
#endif
static const fr_st_tim_route_t fr_st_tim_routes[] = {
  {TIMG9_BASE, TIMG9_INT_IRQn, {IOMUX_PINCM66, IOMUX_PINCM67, 0xFF, 0xFF}, {0, 1, 0xFF, 0xFF}, {61, 62, 0xFF, 0xFF}, {IOMUX_PINCM66_PF_TIMG9_CCP0, IOMUX_PINCM67_PF_TIMG9_CCP1, 0, 0}},   /* TIM3 -> TIMG9: CH1 PB29 (CCP0), CH2 PB30 (CCP1) */
  {0, 0, {0, 0, 0, 0}, {0, 0, 0, 0}, {0, 0, 0, 0}, {0, 0, 0, 0}}
};
/* the layer defines no TIMG9 vector: the route asks for it */
#define FR_ST_TIM_VECTORS(X) X(TIMG9)
#define fr_st_remap1(port, mask) (0)
#define fr_st_init_split(port, in) (0)
#endif
