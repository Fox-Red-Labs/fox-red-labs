/* ST interrupt names on the MSPM33C321A, included by stm32_hal_mspm0.h. Names checked against mspm33c321x.h (SDK 1.04.00.00).
   Unlike the MSPM0, every timer instance and every GPIO port has its own vector, so two ST timers run side by side with their own priorities. */
#ifndef STM32_HAL_MSPM33_IRQ_H
#define STM32_HAL_MSPM33_IRQ_H
#define FR_IRQ_NONE ((IRQn_Type)-20)   /* ST interrupt of a peripheral this layer does not route */
void fr_nvic_enable(int irq);
void fr_nvic_disable(int irq);
#define HAL_NVIC_EnableIRQ(i)  fr_nvic_enable((int)(i))
#define HAL_NVIC_DisableIRQ(i) fr_nvic_disable((int)(i))
#define HAL_NVIC_SystemReset() NVIC_SystemReset()
void HAL_NVIC_SetPriorityGrouping(uint32_t group);
uint32_t HAL_NVIC_GetPriorityGrouping(void);
void HAL_NVIC_GetPriority(IRQn_Type irq, uint32_t group, uint32_t *p, uint32_t *s);
/* GPIO: ST's EXTI lines are the pin numbers; here the interrupt belongs to the port (GPIOA_INT, GPIOB_INT, GPIOC_INT) */
#define FR_IRQ_EXTI ((IRQn_Type)-30)  /* ST's one EXTI line interrupt covers every port here: enabling it enables GPIOA, GPIOB and GPIOC (fr_nvic_enable) */
#define EXTI0_IRQn      FR_IRQ_EXTI
#define EXTI1_IRQn      FR_IRQ_EXTI
#define EXTI2_IRQn      FR_IRQ_EXTI
#define EXTI3_IRQn      FR_IRQ_EXTI
#define EXTI4_IRQn      FR_IRQ_EXTI
#define EXTI0_1_IRQn    FR_IRQ_EXTI
#define EXTI2_3_IRQn    FR_IRQ_EXTI
#define EXTI4_15_IRQn   FR_IRQ_EXTI
#define EXTI9_5_IRQn    FR_IRQ_EXTI
#define EXTI15_10_IRQn  FR_IRQ_EXTI
#define FR_UART_IRQn UC12_INT_IRQn
#define USART1_IRQn FR_UART_IRQn
#define USART2_IRQn FR_UART_IRQn
#define USART2_LPUART2_IRQn FR_UART_IRQn
#define USART3_4_LPUART1_IRQn FR_UART_IRQn
#define LPUART1_IRQn FR_UART_IRQn
#define USART3_4_IRQn FR_IRQ_NONE
#define USART3_IRQn FR_IRQ_NONE
#define USART6_IRQn FR_IRQ_NONE
#define UART4_IRQn FR_IRQ_NONE
#define UART5_IRQn FR_IRQ_NONE
/* timers: TIM1 and TIM8 on the two advanced timers (TIMA0_0, TIMA0_1), TIM2 on the 32-bit TIMG12, TIM3 to TIM7 on TIMG4_0, TIMG4_1, TIMG8_0, TIMG8_1 */
#define TIM1_IRQn TIMA0_0_INT_IRQn
#define TIM1_BRK_UP_TRG_COM_IRQn TIMA0_0_INT_IRQn
#define TIM1_CC_IRQn TIMA0_0_INT_IRQn
#define TIM1_UP_TIM10_IRQn TIMA0_0_INT_IRQn
#define TIM1_UP_TIM16_IRQn TIMA0_0_INT_IRQn
#define TIM1_BRK_TIM9_IRQn TIMA0_0_INT_IRQn
#define TIM1_TRG_COM_TIM11_IRQn TIMA0_0_INT_IRQn
#define TIM8_UP_TIM13_IRQn TIMA0_1_INT_IRQn
#define TIM8_CC_IRQn TIMA0_1_INT_IRQn
#define TIM8_BRK_TIM12_IRQn TIMA0_1_INT_IRQn
#define TIM8_TRG_COM_TIM14_IRQn TIMA0_1_INT_IRQn
#define TIM2_IRQn TIMG12_0_INT_IRQn
#define TIM5_IRQn TIMG12_0_INT_IRQn
#define TIM3_IRQn TIMG4_0_INT_IRQn
#define TIM4_IRQn TIMG4_1_INT_IRQn
#define TIM6_IRQn TIMG8_0_INT_IRQn
#define TIM6_DAC_IRQn TIMG8_0_INT_IRQn
#define TIM6_DAC_LPTIM1_IRQn TIMG8_0_INT_IRQn
#define TIM7_IRQn TIMG8_1_INT_IRQn
#define TIM7_LPTIM2_IRQn TIMG8_1_INT_IRQn
#define TIM14_IRQn TIMG4_2_INT_IRQn
#define TIM16_IRQn TIMG4_3_INT_IRQn
#define TIM17_IRQn TIMG4_3_INT_IRQn
#define TIM15_IRQn TIMG4_2_INT_IRQn
/* DMA0 has 4 channels (2 full); the layer uses it */
#define DMA1_Channel1_IRQn DMA0_INT_IRQn
#define DMA1_Channel2_3_IRQn DMA0_INT_IRQn
#define DMA1_Ch4_7_DMAMUX1_OVR_IRQn DMA0_INT_IRQn
#define DMA1_Channel4_5_6_7_IRQn DMA0_INT_IRQn
#define DMA1_Stream0_IRQn DMA0_INT_IRQn
#define DMA1_Stream1_IRQn DMA0_INT_IRQn
#define DMA1_Stream2_IRQn DMA0_INT_IRQn
#define DMA1_Stream3_IRQn DMA0_INT_IRQn
#define DMA1_Stream4_IRQn DMA0_INT_IRQn
#define DMA1_Stream5_IRQn DMA0_INT_IRQn
#define DMA1_Stream6_IRQn DMA0_INT_IRQn
#define DMA1_Stream7_IRQn DMA0_INT_IRQn
#define DMA2_Stream0_IRQn DMA0_INT_IRQn
#define DMA2_Stream1_IRQn DMA0_INT_IRQn
#define DMA2_Stream2_IRQn DMA0_INT_IRQn
#define DMA2_Stream3_IRQn DMA0_INT_IRQn
#define DMA2_Stream5_IRQn DMA0_INT_IRQn
#define DMA2_Stream6_IRQn DMA0_INT_IRQn
#define DMA2_Stream7_IRQn DMA0_INT_IRQn
#define ADC1_IRQn ADC0_INT_PUB1_INT_IRQn
#define ADC_IRQn ADC0_INT_PUB1_INT_IRQn
#define ADC1_COMP_IRQn ADC0_INT_PUB1_INT_IRQn
#define ADC1_2_IRQn ADC0_INT_PUB1_INT_IRQn
#define RNG_IRQn TRNG_INT_IRQn
#define AES_IRQn AESADV_INT_IRQn
#define HASH_RNG_IRQn TRNG_INT_IRQn
#define I2C1_IRQn FR_IRQ_NONE
#define I2C1_EV_IRQn FR_IRQ_NONE
#define I2C1_ER_IRQn FR_IRQ_NONE
#define I2C2_IRQn FR_IRQ_NONE
#define I2C2_EV_IRQn FR_IRQ_NONE
#define I2C2_ER_IRQn FR_IRQ_NONE
#define I2C2_3_IRQn FR_IRQ_NONE
#define SPI1_IRQn FR_IRQ_NONE
#define SPI2_IRQn FR_IRQ_NONE
#define SPI2_3_IRQn FR_IRQ_NONE
#define RTC_IRQn FR_IRQ_NONE
#define RTC_TAMP_IRQn FR_IRQ_NONE
#define RTC_Alarm_IRQn FR_IRQ_NONE
#define RTC_WKUP_IRQn FR_IRQ_NONE
#define FLASH_IRQn FR_IRQ_NONE
#define RCC_IRQn FR_IRQ_NONE
#define RCC_CRS_IRQn FR_IRQ_NONE
#define PVD_IRQn FR_IRQ_NONE
#define PVD_VDDIO2_IRQn FR_IRQ_NONE
#define WWDG_IRQn FR_IRQ_NONE
#endif
