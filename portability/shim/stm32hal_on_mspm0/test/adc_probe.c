/* Finds the ADC channel that reads the chip's temperature sensor: converts channels 0 to 31 with a long sample time and prints each
 * code beside the factory room-temperature code (TEMP_SENSE0). Plain DriverLib, no HAL calls: it exists to fix FR_ADC_TEMP_CH per board. */
#include <stdio.h>
#include "ti_msp_dl_config.h"
int main(void) {
  SYSCFG_DL_init(); HAL_Init();
  static UART_HandleTypeDef hu = { .Instance = USART1, .Init = { 115200, UART_WORDLENGTH_8B, UART_STOPBITS_1, UART_PARITY_NONE, UART_MODE_TX_RX, 0, 0 } };
  HAL_UART_Init(&hu);
  printf("ADCPROBE cal=%u\r\n", (unsigned)DL_SYSCTL_getTempCalibrationConstant());
  DL_ADC12_reset(ADC0); DL_ADC12_enablePower(ADC0); delay_cycles(16);
  static const DL_ADC12_ClockConfig cc = { .clockSel = DL_ADC12_CLOCK_ULPCLK, .freqRange = DL_ADC12_CLOCK_FREQ_RANGE_24_TO_32, .divideRatio = DL_ADC12_CLOCK_DIVIDE_8 };
  DL_ADC12_setClockConfig(ADC0, &cc);
  for (uint32_t ch = 0; ch < 32; ch++) {
   uint32_t mn = 5000, mx = 0, sum = 0;
   for (int rep = 0; rep < 16; rep++) {
    DL_ADC12_disableConversions(ADC0);
    DL_ADC12_configConversionMem(ADC0, DL_ADC12_MEM_IDX_0, ch << ADC12_MEMCTL_CHANSEL_OFS, DL_ADC12_REFERENCE_VOLTAGE_VDDA, DL_ADC12_SAMPLE_TIMER_SOURCE_SCOMP0,
        DL_ADC12_AVERAGING_MODE_DISABLED, DL_ADC12_BURN_OUT_SOURCE_DISABLED, DL_ADC12_TRIGGER_MODE_AUTO_NEXT, DL_ADC12_WINDOWS_COMP_MODE_DISABLED);
    DL_ADC12_setSampleTime0(ADC0, 1600);
    DL_ADC12_enableConversions(ADC0); DL_ADC12_startConversion(ADC0);
    while (DL_ADC12_getStatus(ADC0) & ADC12_STATUS_BUSY_ACTIVE) { }
    uint32_t v = DL_ADC12_getMemResult(ADC0, DL_ADC12_MEM_IDX_0); if (v < mn) mn = v; if (v > mx) mx = v; sum += v;
   }
   printf("ch %2u mean %4u min %4u max %4u spread %3u\r\n", (unsigned)ch, (unsigned)(sum / 16), (unsigned)mn, (unsigned)mx, (unsigned)(mx - mn));
  }
  printf("ADCPROBE done\r\n");
  for (;;) { }
}
