/* L1306 probe: does the event fabric count a timer's period event? TIMG0 (10 ms) publishes its zero event on channel 1; TIMG4 in edge-count-up compare mode takes
   it from its subscriber 0 as capture input 0. Prints the count each second. Needs no wires. */
#include <stdio.h>
#include "ti_msp_dl_config.h"
static UART_HandleTypeDef huart = { .Instance = USART1, .Init = { 115200, UART_WORDLENGTH_8B, UART_STOPBITS_1, UART_PARITY_NONE, UART_MODE_TX_RX, 0, 0 } };
int main(void) {
  SYSCFG_DL_init(); HAL_Init(); HAL_UART_Init(&huart);
  printf("probe start\r\n");
  DL_Timer_reset(TIMG4); DL_Timer_enablePower(TIMG4); DL_Timer_reset(TIMG0); DL_Timer_enablePower(TIMG0); delay_cycles(64);
  DL_Timer_ClockConfig cc4 = { .clockSel = DL_TIMER_CLOCK_BUSCLK, .divideRatio = DL_TIMER_CLOCK_DIVIDE_1, .prescale = 0 };
  DL_Timer_setClockConfig(TIMG4, &cc4);
  DL_Timer_CompareConfig cmp = { .compareMode = DL_TIMER_COMPARE_MODE_EDGE_COUNT_UP, .count = 0xFFFF, .startTimer = DL_TIMER_STOP,
                                 .edgeDetectMode = DL_TIMER_COMPARE_EDGE_DETECTION_MODE_RISING, .inputChan = DL_TIMER_INPUT_CHAN_0, .inputInvMode = DL_TIMER_CC_INPUT_INV_NOINVERT };
  DL_Timer_initCompareMode(TIMG4, &cmp);
  DL_Timer_setCaptureCompareInput(TIMG4, DL_TIMER_CC_INPUT_INV_NOINVERT, DL_TIMER_CC_IN_SEL_FSUB0, DL_TIMER_CC_0_INDEX);
  DL_Timer_setSubscriberChanID(TIMG4, DL_TIMER_SUBSCRIBER_INDEX_0, 1);
  DL_Timer_enableClock(TIMG4);
  DL_Timer_ClockConfig cc0 = { .clockSel = DL_TIMER_CLOCK_BUSCLK, .divideRatio = DL_TIMER_CLOCK_DIVIDE_1, .prescale = 99 };
  DL_Timer_setClockConfig(TIMG0, &cc0);
  DL_Timer_TimerConfig tc = { .timerMode = DL_TIMER_TIMER_MODE_PERIODIC, .period = 3199, .startTimer = DL_TIMER_STOP };
  DL_Timer_initTimerMode(TIMG0, &tc);
  DL_Timer_setPublisherChanID(TIMG0, DL_TIMER_PUBLISHER_INDEX_0, 1);
  DL_Timer_enableEvent(TIMG0, DL_TIMER_EVENT_ROUTE_1, DL_TIMER_EVENT_ZERO_EVENT);
  DL_Timer_enableClock(TIMG0);
  DL_Timer_startCounter(TIMG4);
  DL_Timer_startCounter(TIMG0);
  for (int i = 0; i < 8; i++) { HAL_Delay(1000); printf("t=%d count=%d\r\n", i + 1, (int)DL_Timer_getTimerCount(TIMG4)); }
  for (;;) { }
}
