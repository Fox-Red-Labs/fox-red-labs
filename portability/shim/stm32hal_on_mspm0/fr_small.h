/* The two small MSPM0 chips (LP-MSPM0L1306 and LP-MSPM0C1104) in the STM32 HAL layer. Included by stm32_hal_mspm0.h when FR_SMALL is set.
   They have no TIMG6, TIMG7 or (L1306) TIMA0, no GPIOB and, on the C1104, no UART1 and no working SysTick. The layer's code names those, so this
   file aliases each missing name to a timer the chip has; the layer's own tables then work unchanged. Two ST timers that map to one chip timer
   cannot both be used, as on the other chips. */
#ifndef FR_SMALL_H
#define FR_SMALL_H
#if defined(FR_BOARD_L1306)
/* L1306: TIMG0, TIMG1, TIMG2 and TIMG4 (all general-purpose, 16-bit). ST TIM2/TIM5 -> TIMG4, TIM1/TIM3 -> TIMG2, TIM4/TIM8 -> TIMG1, TIM6/TIM7/TIM14.. -> TIMG0 */
#define TIMG6_BASE TIMG4_BASE
#define TIMG6 TIMG4
#define TIMG6_INT_IRQn TIMG4_INT_IRQn
#define TIMG6_IRQHandler TIMG4_IRQHandler
#define TIMG7_BASE TIMG2_BASE
#define TIMG7 TIMG2
#define TIMG7_INT_IRQn TIMG2_INT_IRQn
#define TIMG7_IRQHandler TIMG2_IRQHandler
#define TIMA0_BASE TIMG1_BASE
#define TIMA0 TIMG1
#define TIMA0_INT_IRQn TIMG1_INT_IRQn
#define TIMA0_IRQHandler TIMG1_IRQHandler
#define FR_TIM_HAS_FOURCC 0
#define FR_FLASH_CHIP_END 0x10000u   /* 64 kB */
#define FR_UART_TX_PINCM IOMUX_PINCM9      /* UART0 on PA8 (TX) and PA9 (RX), the LaunchPad kit's backchannel */
#define FR_UART_TX_FUNC IOMUX_PINCM9_PF_UART0_TX
#define FR_UART_RX_PINCM IOMUX_PINCM10
#define FR_UART_RX_FUNC IOMUX_PINCM10_PF_UART0_RX
#elif defined(FR_BOARD_C1104)
/* C1104: TIMG8, TIMG14 and TIMA0 only; TIMG14 is the 1 ms tick (SysTick does nothing on this chip). ST TIM6/TIM7/TIM14.. -> TIMG8, everything else -> TIMA0 */
#define TIMG0_BASE TIMG8_BASE
#define TIMG0 TIMG8
#define TIMG0_INT_IRQn TIMG8_INT_IRQn
#define TIMG0_IRQHandler TIMG8_IRQHandler
#define TIMG6_BASE TIMA0_BASE
#define TIMG6 TIMA0
#define TIMG6_INT_IRQn TIMA0_INT_IRQn
#define TIMG6_IRQHandler TIMA0_IRQHandler
#define TIMG7_BASE TIMA0_BASE
#define TIMG7 TIMA0
#define TIMG7_INT_IRQn TIMA0_INT_IRQn
#define FR_TIMG6_TIMG7_ONE_VECTOR 1
#define FR_TIM_HAS_FOURCC 1
#define FR_FLASH_CHIP_END 0x4000u    /* 16 kB */
#define FR_UART_TX_PINCM IOMUX_PINCM28      /* UART0 on PA27 (TX) and PA26 (RX), the LaunchPad kit's backchannel */
#define FR_UART_TX_FUNC IOMUX_PINCM28_PF_UART0_TX
#define FR_UART_RX_PINCM IOMUX_PINCM27
#define FR_UART_RX_FUNC IOMUX_PINCM27_PF_UART0_RX
#define DMA_UART0_TX_TRIG DMA_SOFTWARE_TRIG   /* the C1104 DMA has no UART trigger: the *_DMA calls return HAL_ERROR (FR_TINY) */
#define DMA_UART0_RX_TRIG DMA_SOFTWARE_TRIG
#define FR_M2M_CH 0                 /* one DMA channel: the memory copy takes it */
#define FR_M2M_IIDX DL_DMA_EVENT_IIDX_DMACH0
#define FR_M2M_INT DL_DMA_INTERRUPT_CHANNEL0
#define FR_TICK_TIMER TIMG14
#define FR_TICK_TIMER_IRQn TIMG14_INT_IRQn
#endif
#define LPTIM_InitTypeDef FR_gen_LPTIM_InitTypeDef   /* stm32_hal_lptim.h replaces the generated flat structure and the opaque instance type */
#define LPTIM_TypeDef FR_gen_LPTIM_TypeDef
#ifndef GPIOB
#define GPIOB ((GPIO_Regs *)0)      /* no port B: ST's GPIOB pins are accepted with no effect */
#endif
#define WWDT1 WWDT0                 /* the one window watchdog the chip has behind ST's WWDG */
#endif
/* Which vector handlers go into the image. build.sh looks at what the program's own objects call and passes FR_WANT_* (FR_FEATURES_SCANNED);
   a build that did not scan keeps them all. A handler left out costs nothing, and the chip's default handler answers its vector. */
#ifndef FR_FEATURES_SCANNED
#define FR_WANT_UART_IRQ 1
#define FR_WANT_DMA 1
#define FR_WANT_ADC_IRQ 1
#define FR_WANT_TIM 1
#define FR_WANT_GPIO_IRQ 1
#define FR_WANT_RTC 1
#endif
