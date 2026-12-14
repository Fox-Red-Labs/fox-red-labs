/* STM32 LL on MSPM0: the LL calls with real bodies (see stm32_ll_mspm0.h). */
#ifdef FR_COMPANION_AM13      /* built by am13e230/stm32g4-hal/compat for the LP-AM13E230, see compat/README.md */
#include "st_am13_compat.h"
#else
#include "stm32_hal_mspm0.h"
#endif

/* ---- GPIO: each setter updates the pin's remembered mode, pull, speed and output type, then applies the lot through HAL_GPIO_Init ---- */
static struct { uint8_t mode, pull, speed, otype, set; } pinst[2][32];
static int port_idx(GPIO_TypeDef *p) { return p == GPIOA ? 0 : p == GPIOB ? 1 : -1; }
static void ll_apply(GPIO_TypeDef *p, uint32_t pin) {
  int pi = port_idx(p); if (pi < 0) return;
  for (int i = 0; i < 32; i++) if ((pin >> i) & 1u) {
    GPIO_InitTypeDef g = { 1u << i, 0, pinst[pi][i].pull, pinst[pi][i].speed, 0 };
    uint32_t m = pinst[pi][i].mode;
    g.Mode = m == LL_GPIO_MODE_OUTPUT ? (pinst[pi][i].otype ? GPIO_MODE_OUTPUT_OD : GPIO_MODE_OUTPUT_PP) : m == LL_GPIO_MODE_ALTERNATE ? GPIO_MODE_AF_PP : m == LL_GPIO_MODE_ANALOG ? GPIO_MODE_ANALOG : GPIO_MODE_INPUT;
    HAL_GPIO_Init(p, &g);
  }
}
void LL_GPIO_SetPinMode(GPIO_TypeDef *p, uint32_t pin, uint32_t mode) { int pi = port_idx(p); if (pi < 0) return; for (int i = 0; i < 32; i++) if ((pin >> i) & 1u) pinst[pi][i].mode = (uint8_t)mode; ll_apply(p, pin); }
uint32_t LL_GPIO_GetPinMode(GPIO_TypeDef *p, uint32_t pin) { int pi = port_idx(p); return pi < 0 ? 0u : pinst[pi][__builtin_ctz(pin)].mode; }
void LL_GPIO_SetPinPull(GPIO_TypeDef *p, uint32_t pin, uint32_t pull) { int pi = port_idx(p); if (pi < 0) return; for (int i = 0; i < 32; i++) if ((pin >> i) & 1u) pinst[pi][i].pull = (uint8_t)pull; ll_apply(p, pin); }
uint32_t LL_GPIO_GetPinPull(GPIO_TypeDef *p, uint32_t pin) { int pi = port_idx(p); return pi < 0 ? 0u : pinst[pi][__builtin_ctz(pin)].pull; }
void LL_GPIO_SetPinSpeed(GPIO_TypeDef *p, uint32_t pin, uint32_t speed) { int pi = port_idx(p); if (pi < 0) return; for (int i = 0; i < 32; i++) if ((pin >> i) & 1u) pinst[pi][i].speed = (uint8_t)speed; }
void LL_GPIO_SetPinOutputType(GPIO_TypeDef *p, uint32_t pin, uint32_t type) { int pi = port_idx(p); if (pi < 0) return; for (int i = 0; i < 32; i++) if ((pin >> i) & 1u) pinst[pi][i].otype = (uint8_t)type; ll_apply(p, pin); }
ErrorStatus LL_GPIO_Init(GPIO_TypeDef *p, LL_GPIO_InitTypeDef *in) {
  int pi = port_idx(p); if (pi < 0) return SUCCESS;
  for (int i = 0; i < 32; i++) if ((in->Pin >> i) & 1u) {
    pinst[pi][i].mode = (uint8_t)in->Mode; pinst[pi][i].pull = (uint8_t)in->Pull; pinst[pi][i].speed = (uint8_t)in->Speed; pinst[pi][i].otype = (uint8_t)in->OutputType;
  }
  ll_apply(p, in->Pin);
  return SUCCESS;
}
ErrorStatus LL_GPIO_DeInit(GPIO_TypeDef *p) { HAL_GPIO_DeInit(p, 0xFFFFu); return SUCCESS; }
void LL_GPIO_StructInit(LL_GPIO_InitTypeDef *in) { in->Pin = LL_GPIO_PIN_ALL; in->Mode = LL_GPIO_MODE_ANALOG; in->Speed = LL_GPIO_SPEED_FREQ_LOW; in->OutputType = LL_GPIO_OUTPUT_PUSHPULL; in->Pull = LL_GPIO_PULL_NO; in->Alternate = 0; }

/* ---- clocks and time: real calls are in stm32_ll_rcc.inc (compiled with stm32_hal_compat.c); the companion for the LP-AM13E230 keeps these ---- */
#ifdef FR_COMPANION_AM13
static uint32_t sysclk_src;
void LL_RCC_SetSysClkSource(uint32_t src) { sysclk_src = src; }
uint32_t LL_RCC_GetSysClkSource(void) { return sysclk_src << 2; }
void LL_RCC_GetSystemClocksFreq(LL_RCC_ClocksTypeDef *c) { c->SYSCLK_Frequency = c->HCLK_Frequency = c->PCLK1_Frequency = c->PCLK2_Frequency = FR_CPUCLK_HZ; }
void LL_SetSystemCoreClock(uint32_t hz) { (void)hz; SystemCoreClock = FR_CPUCLK_HZ; }       /* the clock is SysConfig's, whatever the program computed */
void LL_InitTick(uint32_t hclk, uint32_t ticks) { (void)hclk; SysTick->LOAD = (FR_CPUCLK_HZ / ticks) - 1u; SysTick->VAL = 0; SysTick->CTRL = SysTick_CTRL_CLKSOURCE_Msk | SysTick_CTRL_ENABLE_Msk | (SysTick->CTRL & SysTick_CTRL_TICKINT_Msk); }   /* the tick interrupt stays on if HAL_Init turned it on */
void LL_Init1msTick(uint32_t hclk) { LL_InitTick(hclk, 1000u); }
void LL_mDelay(uint32_t ms) {
  (void)SysTick->CTRL;                                     /* reading clears the count flag */
  uint32_t n = ms == 0xFFFFFFFFu ? ms : ms + 1u;
  while (n) { if (SysTick->CTRL & SysTick_CTRL_COUNTFLAG_Msk) n--; }
}
ErrorStatus LL_PLL_ConfigSystemClock_HSI(LL_UTILS_PLLInitTypeDef *p, LL_UTILS_ClkInitTypeDef *c) { (void)p; (void)c; return SUCCESS; }
ErrorStatus LL_PLL_ConfigSystemClock_HSE(uint32_t hse, uint32_t bypass, LL_UTILS_PLLInitTypeDef *p, LL_UTILS_ClkInitTypeDef *c) { (void)hse; (void)bypass; (void)p; (void)c; return SUCCESS; }
#endif

/* ---- EXTI: line n is pin n; the port comes from SetEXTISource ----
   ST's port and line arguments are generated numbers (LL_EXTI_CONFIG_PORTA, LL_SYSCFG_EXTI_LINE3 and so on). PORTA is GPIOA, PORTB is GPIOB; ST's nucleo button is on port C, so
   PORTC and above, and a line never set, mean the board's user-button port (USER_BUTTON_GPIO_PORT). Each line keeps its own port. */
static uint8_t exti_port[16];            /* 0 = not set (the button's port), 1 = GPIOA, 2 = GPIOB */
static int exti_line_no(uint32_t line) {
#define FR_LN(n) if (line == LL_EXTI_CONFIG_LINE##n || line == LL_SYSCFG_EXTI_LINE##n) return n;
  FR_LN(0) FR_LN(1) FR_LN(2) FR_LN(3) FR_LN(4) FR_LN(5) FR_LN(6) FR_LN(7) FR_LN(8) FR_LN(9) FR_LN(10) FR_LN(11) FR_LN(12) FR_LN(13) FR_LN(14) FR_LN(15)
#undef FR_LN
  for (int n = 0; n < 16; n++) if (line == (1u << n)) return n;        /* a bit mask, as LL_EXTI_LINE_n */
  return -1;
}
static uint8_t exti_port_code(uint32_t port) {
  if (port == LL_EXTI_CONFIG_PORTA || port == LL_SYSCFG_EXTI_PORTA) return 1;
  if (port == LL_EXTI_CONFIG_PORTB || port == LL_SYSCFG_EXTI_PORTB) return 2;
  return 0;
}
static GPIO_TypeDef *exti_gpio(int n) { return exti_port[n] == 1 ? GPIOA : exti_port[n] == 2 ? GPIOB : USER_BUTTON_GPIO_PORT; }
void LL_EXTI_SetEXTISource(uint32_t port, uint32_t line) { int n = exti_line_no(line); if (n >= 0) exti_port[n] = exti_port_code(port); }
void LL_EXTI_StructInit(LL_EXTI_InitTypeDef *in) { memset(in, 0, sizeof *in); in->LineCommand = DISABLE; in->Mode = LL_EXTI_MODE_IT; in->Trigger = LL_EXTI_TRIGGER_FALLING; }
ErrorStatus LL_EXTI_DeInit(void) { return SUCCESS; }
ErrorStatus LL_EXTI_Init(LL_EXTI_InitTypeDef *in) {
  for (int n = 0; n < 16; n++) {
    if (!(in->Line_0_31 & (1u << n))) continue;
    GPIO_InitTypeDef g = { 1u << n, in->Trigger == LL_EXTI_TRIGGER_RISING ? GPIO_MODE_IT_RISING : in->Trigger == LL_EXTI_TRIGGER_FALLING ? GPIO_MODE_IT_FALLING : GPIO_MODE_IT_RISING_FALLING, GPIO_PULLUP, 0, 0 };
#ifdef FR_COMPANION_AM13     /* TI's layer has no pin-interrupt mode in HAL_GPIO_Init to switch off; the line is accepted */
    (void)g;
#else
    if (in->LineCommand == ENABLE && in->Trigger != LL_EXTI_TRIGGER_NONE) HAL_GPIO_Init(exti_gpio(n), &g); else DL_GPIO_disableInterrupt(exti_gpio(n), 1u << n);
#endif
  }
  return SUCCESS;
}

/* ---- BSP: the Nucleo's LED and user button, on the LaunchPad kit's LED and a free pin (PB13 with a pull-up: no button is wired there) ---- */
#ifdef FR_COMPANION_AM13
#define FR_LED_PORT GPIOA
#define FR_LED_PIN  GPIO_PIN_5      /* LED4 on the LP-AM13E230 */
#elif defined(__MSPM33C321A__)
#define FR_LED_PORT GPIOC
#define FR_LED_PIN  GPIO_PIN_27      /* the LaunchPad kit's green LED: no header pin is driven */
#elif defined(FR_BOARD_C1104)
#define FR_LED_PORT GPIOA
#define FR_LED_PIN  GPIO_PIN_22      /* LED1 on the LP-MSPM0C1104 */
#elif defined(__MSPM0G5187__)
#define FR_LED_PORT GPIOA
#define FR_LED_PIN  GPIO_PIN_17
#else
#define FR_LED_PORT GPIOA
#define FR_LED_PIN  GPIO_PIN_0
#endif
#ifdef FR_TRACE_BSP
#include <stdio.h>
#ifdef __MSPM33C321A__
void fr_trace(const char *text, unsigned v);
#define TRACE(fmt, v) fr_trace((fmt), (v))   /* "<text> t=<n>": built by hand (printf drops numbers on this console and is large for a small process stack) */
#else
#define TRACE(...) printf(__VA_ARGS__)
#endif
#else
#define TRACE(...) ((void)0)
#endif
#ifdef FR_TRACE_BSP
static UART_HandleTypeDef trace_uart = { .Instance = USART1, .Init = { 115200, UART_WORDLENGTH_8B, UART_STOPBITS_1, UART_PARITY_NONE, UART_MODE_TX_RX, 0, 0 } };
static void trace_open(void) { if (!trace_uart.gState) { HAL_UART_Init(&trace_uart); printf("BSP trace open\r\n"); } }
#else
#define trace_open() ((void)0)
#endif
#ifndef FR_OWN_BSP_LED_Init
void BSP_LED_Init(Led_TypeDef led) { trace_open(); (void)led; GPIO_InitTypeDef g = { FR_LED_PIN, GPIO_MODE_OUTPUT_PP, GPIO_NOPULL, GPIO_SPEED_FREQ_LOW, 0 }; HAL_GPIO_Init(FR_LED_PORT, &g); HAL_GPIO_WritePin(FR_LED_PORT, FR_LED_PIN, GPIO_PIN_RESET); }
#endif
#ifndef FR_OWN_BSP_LED_DeInit
void BSP_LED_DeInit(Led_TypeDef led) { (void)led; HAL_GPIO_DeInit(FR_LED_PORT, FR_LED_PIN); }
#endif
#ifndef FR_OWN_BSP_LED_On
void BSP_LED_On(Led_TypeDef led) { (void)led; HAL_GPIO_WritePin(FR_LED_PORT, FR_LED_PIN, GPIO_PIN_SET); TRACE("BSP_LED_On t=%u\r\n", (unsigned)HAL_GetTick()); }
#endif
#ifndef FR_OWN_BSP_LED_Off
void BSP_LED_Off(Led_TypeDef led) { (void)led; HAL_GPIO_WritePin(FR_LED_PORT, FR_LED_PIN, GPIO_PIN_RESET); TRACE("BSP_LED_Off t=%u\r\n", (unsigned)HAL_GetTick()); }
#endif
#ifndef FR_OWN_BSP_LED_Toggle
void BSP_LED_Toggle(Led_TypeDef led) { (void)led; HAL_GPIO_TogglePin(FR_LED_PORT, FR_LED_PIN); TRACE("BSP_LED_Toggle t=%u\r\n", (unsigned)HAL_GetTick()); }
#endif
#ifdef FR_PB_SCRIPT
static volatile uint8_t pb_exti;
#endif
void BSP_PB_Init(Button_TypeDef b, ButtonMode_TypeDef m) {
  (void)b; GPIO_InitTypeDef g = { USER_BUTTON_PIN, m == BUTTON_MODE_EXTI ? GPIO_MODE_IT_FALLING : GPIO_MODE_INPUT, GPIO_PULLUP, GPIO_SPEED_FREQ_LOW, 0 };
  HAL_GPIO_Init(USER_BUTTON_GPIO_PORT, &g);
  if (m == BUTTON_MODE_EXTI) {
#ifdef __MSPM33C321A__
    NVIC_EnableIRQ(GPIOB_INT_IRQn);      /* the button pin is on port B here */
#elif !defined(FR_COMPANION_AM13)
    NVIC_EnableIRQ(GPIOA_INT_IRQn);
#endif
#ifdef FR_PB_SCRIPT
    pb_exti = 1;
#endif
  }
}
void BSP_PB_DeInit(Button_TypeDef b) { (void)b; HAL_GPIO_DeInit(USER_BUTTON_GPIO_PORT, USER_BUTTON_PIN); }
#ifdef FR_PB_SCRIPT
/* Bench option: no button is wired, so an example that waits for a press and a release would wait for ever. With -DFR_PB_SCRIPT the call returns ST's
   level (1 released, 0 pressed, as ST's examples compare it) and the layer presses the button for 500 ms starting 1000 ms into every 3000 ms. */
/* a program that set the button up in EXTI mode gets HAL_GPIO_EXTI_Callback(USER_BUTTON_PIN) once every 3000 ms, 1000 ms after the start of each period */
#ifdef FR_PB_SCRIPT_LL
extern void UserButton_Callback(void) __attribute__((weak));   /* ST's LL examples: the button's interrupt handler calls it */
#endif
__attribute__((weak)) uint8_t fr_iwdg_on;      /* the strong one is in stm32_hal_mspm0.c; the M33 and AM13 builds have no watchdog here */
extern void EXTI4_15_IRQHandler(void) __attribute__((weak));   /* ST's button vector (IWDG_Reset's does the work of its software fault in it, not in a callback) */
void fr_pb_script_tick(uint32_t t) {
  if (pb_exti && (t % 3000u) == 1000u) {
    HAL_GPIO_EXTI_Falling_Callback(USER_BUTTON_PIN); HAL_GPIO_EXTI_Callback(USER_BUTTON_PIN);
    if (EXTI4_15_IRQHandler && fr_iwdg_on) EXTI4_15_IRQHandler();   /* the press as the program's own interrupt handler sees it: only with the watchdog running, because ST's IWDG_Reset handler faults on purpose and
                                                                       a fault before the watchdog is armed (its 4 s LED delay after a reset) would end the program for good */
  }
#ifdef FR_PB_SCRIPT_LL   /* -DFR_PB_SCRIPT_LL (on top of -DFR_PB_SCRIPT): the same press for an LL example, as its UserButton_Callback */
  if (UserButton_Callback && (t % 3000u) == 1000u) UserButton_Callback();
#endif
}
uint32_t BSP_PB_GetState(Button_TypeDef b) { (void)b; uint32_t t = HAL_GetTick() % 3000u; return (t >= 1000u && t < 1500u) ? GPIO_PIN_RESET : GPIO_PIN_SET; }
#else
uint32_t BSP_PB_GetState(Button_TypeDef b) { (void)b; return HAL_GPIO_ReadPin(USER_BUTTON_GPIO_PORT, USER_BUTTON_PIN); }      /* ST's level, the same as the scripted button above: GPIO_PIN_RESET (0) is pressed */
#endif
__weak void BSP_PB_Callback(Button_TypeDef b) { (void)b; }
void BSP_PB_IRQHandler(Button_TypeDef b) { (void)b; }
