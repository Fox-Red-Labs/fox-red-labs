/* HAL_DAC_* on the LP-MSPM0G3519's DAC12 with no wire: the DAC's output pad is PA15, and PA15 is also ADC1 channel 0, so the chip's own ADC reads what the DAC drives.
   One line per row: "D<n> <row> PASS|FAIL <detail>".  BOARD=mspm0g3519 build.sh dac_g3519 boards/mspm0g3519/selftest.syscfg test/dac_g3519.c -DUSE_HAL_DRIVER */
#include <stdio.h>
#include <string.h>
#include "ti_msp_dl_config.h"

static UART_HandleTypeDef huart = { .Instance = USART1, .Init = { 115200, UART_WORDLENGTH_8B, UART_STOPBITS_1, UART_PARITY_NONE, UART_MODE_TX_RX, 0, 0 } };
static void out(const char *s) { HAL_UART_Transmit(&huart, (const uint8_t *)s, (uint16_t)strlen(s), 1000); }
static char line[420];
#define REPORT(n, row, ok, ...) do { int l = snprintf(line, sizeof line, "D%d %s %s ", n, row, (ok) ? "PASS" : "FAIL"); \
  l += snprintf(line + l, sizeof line - l, __VA_ARGS__); snprintf(line + l, sizeof line - l, "\r\n"); out(line); } while (0)

#define ADCX ((ADC12_Regs *)ADC1_BASE)
static DAC_HandleTypeDef hdac;
static uint32_t adc1_read_avg(void) {                    /* ADC1 channel 0 (PA15), VDDA reference, 16 conversions averaged */
  uint32_t sum = 0;
  for (int i = 0; i < 16; i++) {
    DL_ADC12_clearInterruptStatus(ADCX, DL_ADC12_INTERRUPT_MEM0_RESULT_LOADED);
    DL_ADC12_enableConversions(ADCX); DL_ADC12_startConversion(ADCX);
    while (!DL_ADC12_getRawInterruptStatus(ADCX, DL_ADC12_INTERRUPT_MEM0_RESULT_LOADED)) { }      /* wait for this conversion's own flag: the busy bit is not set yet right after the start */
    sum += DL_ADC12_getMemResult(ADCX, DL_ADC12_MEM_IDX_0);
  }
  return sum / 16u;
}
int main(void) {
  SYSCFG_DL_init(); HAL_Init(); HAL_UART_Init(&huart);
  snprintf(line, sizeof line, "\r\nBOOT stm32-hal-dac\r\n"); out(line);
  DL_ADC12_reset(ADCX); DL_ADC12_enablePower(ADCX); delay_cycles(64);
  DL_ADC12_ClockConfig cc = { .clockSel = DL_ADC12_CLOCK_ULPCLK, .freqRange = DL_ADC12_CLOCK_FREQ_RANGE_32_TO_40, .divideRatio = DL_ADC12_CLOCK_DIVIDE_8 };
  DL_ADC12_setClockConfig(ADCX, &cc);
  DL_ADC12_configConversionMem(ADCX, DL_ADC12_MEM_IDX_0, DL_ADC12_INPUT_CHAN_0, DL_ADC12_REFERENCE_VOLTAGE_VDDA, DL_ADC12_SAMPLE_TIMER_SOURCE_SCOMP0,
      DL_ADC12_AVERAGING_MODE_DISABLED, DL_ADC12_BURN_OUT_SOURCE_DISABLED, DL_ADC12_TRIGGER_MODE_AUTO_NEXT, DL_ADC12_WINDOWS_COMP_MODE_DISABLED);
  DL_ADC12_setSampleTime0(ADCX, 2000);
  DL_ADC12_initSingleSample(ADCX, DL_ADC12_REPEAT_MODE_DISABLED, DL_ADC12_SAMPLING_SOURCE_AUTO, DL_ADC12_TRIG_SRC_SOFTWARE, DL_ADC12_SAMP_CONV_RES_12_BIT, DL_ADC12_SAMP_CONV_DATA_FORMAT_UNSIGNED);

  hdac.Instance = (void *)1;
  HAL_StatusTypeDef i = HAL_DAC_Init(&hdac);
  DAC_ChannelConfTypeDef sc = { 0 }; sc.DAC_Trigger = DAC_TRIGGER_NONE; sc.DAC_OutputBuffer = DAC_OUTPUTBUFFER_ENABLE;
  HAL_StatusTypeDef c = HAL_DAC_ConfigChannel(&hdac, &sc, DAC_CHANNEL_1);
  HAL_StatusTypeDef s = HAL_DAC_Start(&hdac, DAC_CHANNEL_1);
  REPORT(1, "dac.init_config_start", i == HAL_OK && c == HAL_OK && s == HAL_OK, "Init %d ConfigChannel %d Start %d (0 is HAL_OK)", (int)i, (int)c, (int)s);

  /* settling: a step from 0 to 2048, read after 1, 5, 20, 50 and 200 ms */
  { static const uint32_t waits[] = { 1, 5, 20, 50, 200 }; char b[160]; int n = 0; b[0] = 0;
    HAL_DAC_SetValue(&hdac, DAC_CHANNEL_1, DAC_ALIGN_12B_R, 0); HAL_Delay(300);
    HAL_DAC_SetValue(&hdac, DAC_CHANNEL_1, DAC_ALIGN_12B_R, 2048); uint32_t t0 = HAL_GetTick();
    for (unsigned k = 0; k < 5; k++) { while ((HAL_GetTick() - t0) < waits[k]) { } n += snprintf(b + n, sizeof b - (unsigned)n, "%ums>%u ", (unsigned)waits[k], (unsigned)adc1_read_avg()); }
    REPORT(5, "dac.settling_0_to_2048", 1, "ADC1 reading after the step: %s", b); }

  static const uint32_t codes[] = { 0, 256, 1024, 2048, 3072, 3840, 4095 }; int bad = 0; char b[160]; int n = 0; b[0] = 0;
  for (unsigned k = 0; k < sizeof codes / sizeof codes[0]; k++) {
    HAL_DAC_SetValue(&hdac, DAC_CHANNEL_1, DAC_ALIGN_12B_R, codes[k]); HAL_Delay(300);
    uint32_t v = adc1_read_avg(); int d = (int)v - (int)codes[k]; if (d < 0) d = -d;
    int tol = codes[k] == 0 || codes[k] == 4095 ? 120 : 80;                       /* the buffer cannot reach the rails exactly */
    if (d > tol) bad++;
    n += snprintf(b + n, sizeof b - (unsigned)n, "%u>%u ", (unsigned)codes[k], (unsigned)v);
  }
  REPORT(2, "dac.into_adc1_ch0", !bad, "12-bit code > ADC1 reading after 300 ms: %s(tolerance 80 counts, 120 at the rails; %d outside)", b, bad);

  HAL_DAC_SetValue(&hdac, DAC_CHANNEL_1, DAC_ALIGN_12B_L, 0x8000u); HAL_Delay(300); uint32_t lft = adc1_read_avg();
  HAL_DAC_SetValue(&hdac, DAC_CHANNEL_1, DAC_ALIGN_8B_R, 0x80u); HAL_Delay(300); uint32_t e = adc1_read_avg();
  int dl = (int)lft - 2048, de = (int)e - 2048; if (dl < 0) dl = -dl; if (de < 0) de = -de;
  REPORT(3, "dac.alignments", dl < 80 && de < 80, "12-bit left-aligned 0x8000 read %u, 8-bit 0x80 read %u (both about 2048); HAL_DAC_GetValue %u", (unsigned)lft, (unsigned)e, (unsigned)HAL_DAC_GetValue(&hdac, DAC_CHANNEL_1));
  HAL_StatusTypeDef st = HAL_DAC_Stop(&hdac, DAC_CHANNEL_1);
  REPORT(4, "dac.stop", st == HAL_OK, "Stop %d", (int)st);
  out("DONE\r\n"); for (;;) { }
}
