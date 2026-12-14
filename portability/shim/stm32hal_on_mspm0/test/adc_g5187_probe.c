/* LP-MSPM0G5187: converts every ADC channel with a long sample time and stores mean, min and max in the RAM structure gAdcMap (plain DriverLib after the layer's HAL_Init; read it with a debugger),
 * then for each channel that has a header pin switches the pin's internal pull-up on, converts, switches the pull-down on, converts, and stores both.
 * It exists to fix the layer's ST-channel map and temperature channel for this board. */
#include <stdio.h>
#include "ti_msp_dl_config.h"
#include "boards/mspm0g5187/fr_pincm.h"
static UART_HandleTypeDef hu __attribute__((unused)) = { .Instance = USART1, .Init = { 115200, UART_WORDLENGTH_8B, UART_STOPBITS_1, UART_PARITY_NONE, UART_MODE_TX_RX, 0, 0 } };
static uint32_t conv(uint32_t ch, uint32_t *mn, uint32_t *mx) {
  uint32_t sum = 0; *mn = 5000; *mx = 0;
  for (int rep = 0; rep < 16; rep++) {
    DL_ADC12_disableConversions(ADC0);
    DL_ADC12_configConversionMem(ADC0, DL_ADC12_MEM_IDX_0, ch << ADC12_MEMCTL_CHANSEL_OFS, DL_ADC12_REFERENCE_VOLTAGE_VDDA, DL_ADC12_SAMPLE_TIMER_SOURCE_SCOMP0,
        DL_ADC12_AVERAGING_MODE_DISABLED, DL_ADC12_BURN_OUT_SOURCE_DISABLED, DL_ADC12_TRIGGER_MODE_AUTO_NEXT, DL_ADC12_WINDOWS_COMP_MODE_DISABLED);
    DL_ADC12_setSampleTime0(ADC0, 1600);
    DL_ADC12_clearInterruptStatus(ADC0, DL_ADC12_INTERRUPT_MEM0_RESULT_LOADED);
    DL_ADC12_enableConversions(ADC0); DL_ADC12_startConversion(ADC0);
    while (!DL_ADC12_getRawInterruptStatus(ADC0, DL_ADC12_INTERRUPT_MEM0_RESULT_LOADED)) { }
    uint32_t v = DL_ADC12_getMemResult(ADC0, DL_ADC12_MEM_IDX_0); if (v < *mn) *mn = v; if (v > *mx) *mx = v; sum += v;
  }
  return sum / 16;
}
/* chip channel -> GPIOA pin (port 0) or GPIOB pin (port 1), from the SysConfig sweep and TI's examples; 0xFF no pin */
static const struct { uint8_t ch, port, pin; } pins[] = { {2,0,25},{3,0,24},{4,1,25},{5,1,24},{6,1,20},{7,0,22},{8,0,21},{9,1,19},{10,1,18},{11,1,17},{12,0,18},{13,0,17},{14,0,16},{15,0,15},{16,0,14},{17,0,13},{18,0,12} };
volatile struct { uint32_t magic, cal; uint32_t mean[32], mn[32], mx[32]; uint32_t up[32], dn[32]; } gAdcMap;   /* read with the debugger: ch -> mean, min, max; pulled up and down by channel */
int main(void) {
  SYSCFG_DL_init(); HAL_Init();
  gAdcMap.cal = DL_SYSCTL_getTempCalibrationConstant();
  DL_ADC12_reset(ADC0); DL_ADC12_enablePower(ADC0); delay_cycles(16);
  static const DL_ADC12_ClockConfig cc = { .clockSel = DL_ADC12_CLOCK_ULPCLK, .freqRange = DL_ADC12_CLOCK_FREQ_RANGE_24_TO_32, .divideRatio = DL_ADC12_CLOCK_DIVIDE_8 };
  DL_ADC12_setClockConfig(ADC0, &cc);
  { uint32_t a, c; HAL_Delay(5); conv(28, &a, &c); conv(28, &a, &c); }        /* warm-up: the first conversions after power-up read 0 */
  for (uint32_t ch = 0; ch < 32; ch++) { uint32_t mn, mx; gAdcMap.mean[ch] = conv(ch, &mn, &mx); gAdcMap.mn[ch] = mn; gAdcMap.mx[ch] = mx; }
  for (unsigned k = 0; k < sizeof pins / sizeof pins[0]; k++) {
    uint32_t pincm = (pins[k].port ? FR_PINCM_B[pins[k].pin] : FR_PINCM_A[pins[k].pin]) - 1u, mn, mx;
    DL_GPIO_initDigitalInputFeatures(pincm, DL_GPIO_INVERSION_DISABLE, DL_GPIO_RESISTOR_PULL_UP, DL_GPIO_HYSTERESIS_DISABLE, DL_GPIO_WAKEUP_DISABLE); delay_cycles(320000);
    gAdcMap.up[pins[k].ch] = conv(pins[k].ch, &mn, &mx);
    DL_GPIO_initDigitalInputFeatures(pincm, DL_GPIO_INVERSION_DISABLE, DL_GPIO_RESISTOR_PULL_DOWN, DL_GPIO_HYSTERESIS_DISABLE, DL_GPIO_WAKEUP_DISABLE); delay_cycles(320000);
    gAdcMap.dn[pins[k].ch] = conv(pins[k].ch, &mn, &mx);
    DL_GPIO_initPeripheralAnalogFunction(pincm);
  }
  gAdcMap.magic = 0xADC0D0E5;
  for (;;) { }
}
