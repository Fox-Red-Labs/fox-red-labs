/* Check: ST's VREFBUF calls (HAL_SYSCFG_EnableVREFBUF, _DisableVREFBUF, _VREFBUF_VoltageScalingConfig, _TrimmingConfig, _HighImpedanceConfig) put the chip's internal 2.5 V reference
   under every ADC conversion and take it away again. The MSI PLL calls (HAL_RCCEx_*MSIPLLMode) do nothing and are checked as before.
   Build: BOARD=mspm0g3519|mspm0g5187|mspm0l2228 build.sh vrefbuf_check boards/<board>/selftest.syscfg test/vrefbuf_check.c -DUSE_HAL_DRIVER -DSTM32G474xx
   (the chip define says the source is an STM32G4, whose scale 1 is 2.5 V; without it every scale returns HAL_ERROR, which V1 reports).
   What each check needs. V1 to V6, V8: nothing, no wire. The ADC converts the chip's own temperature sensor, whose voltage does not depend on the reference, so the same input is read
   once against VDDA and once against 2.5 V. V7 (G3519 only, the board with a DAC): nothing. A scope or meter on the VREF+ pad (PA23 on the LP-MSPM0G3519) would show 2.5 V during V3
   and is not needed for a PASS.
   V1 scale 1 (2.5 V) enable returns HAL_OK, and the VREF block is powered and ready after it
   V2 scales 0 (2.048 V) and 2 (2.9 V) return HAL_ERROR and leave the reference on VDDA (the chip has neither voltage)
   V3 the same input read against VDDA and against 2.5 V: raw(2.5 V) / raw(VDDA) is VDDA / 2.5 V = 1.32 at the LaunchPad kit's 3.3 V, allowed 1.25 to 1.39 (the sensor reading moves a
      little between the two reads); the line prints the ratio times 1000
   V4 disable returns the conversion memories to VDDA: the memory's reference field reads VDDA and the ratio against the first VDDA read is 0.95 to 1.05
   V5 HIGH_IMPEDANCE_ENABLE (not built for the C1104, which has no VREF+ pad: reads PASS) selects the outside-reference input for the conversion memories (the field reads EXTREF) and HIGH_IMPEDANCE_DISABLE selects 2.5 V again
   V6 a trim call and the no-op calls return and change nothing: the memory's reference field is the same before and after
   V7 (DAC boards) the DAC's reference source is the VREF+ pad while the block is on and VDDA after disable
   V8 the MSI PLL calls leave the VREF block's power state alone
   Each line is "VBUF Vn <name> PASS|FAIL <numbers>"; "VBUF DONE pass=<n> fail=<n>" ends a round. Expectation: port/EXPECTATION-equivalents-2026-12-11.txt (the old
   port/EXPECTATION-vrefbuf-msipll-2026-12-11.txt covers the version that returned HAL_ERROR). */
#include <stdio.h>
#include <string.h>
#include "ti_msp_dl_config.h"
static UART_HandleTypeDef huart = { .Instance = USART1, .Init = { 115200, UART_WORDLENGTH_8B, UART_STOPBITS_1, UART_PARITY_NONE, UART_MODE_TX_RX, 0, 0 } };
static ADC_HandleTypeDef hadc;
static void say(const char *s) { HAL_UART_Transmit(&huart, (const uint8_t *)s, (uint16_t)strlen(s), 1000); }
static void line(int n, const char *name, int ok, unsigned a, unsigned b, unsigned *pass, unsigned *fail) {
  char l[100]; snprintf(l, sizeof l, "VBUF V%d %s %s %u %u\r\n", n, name, ok ? "PASS" : "FAIL", a, b); say(l);
  if (ok) (*pass)++; else (*fail)++;
}
static uint32_t vref_state(void) { return DL_VREF_isPowerEnabled(VREF) ? (0x80000000u | VREF->CTL0) : 0u; }
#ifdef ADC0_BASE
static uint32_t mem_ref(void) { return ADC0->ULLMEM.MEMCTL[0] & ADC12_MEMCTL_VRSEL_MASK; }   /* the reference field of rank 1 */
#else                                                  /* the M33 board: its ADC is the high-speed one, the layer's ADC calls return HAL_ERROR there; the test builds and reports FAIL */
#define DL_ADC12_REFERENCE_VOLTAGE_VDDA 0u
#define DL_ADC12_REFERENCE_VOLTAGE_INTREF 1u
#define DL_ADC12_REFERENCE_VOLTAGE_EXTREF 2u
static uint32_t mem_ref(void) { return 0xFFu; }
#endif
/* the mean of 8 conversions of the temperature sensor with the reference the layer holds now (ConfigChannel takes it); 0 when a conversion fails */
static unsigned sensor_mean(void) {
  ADC_ChannelConfTypeDef cc = { .Channel = ADC_CHANNEL_TEMPSENSOR, .Rank = ADC_REGULAR_RANK_1, .SamplingTime = ADC_SAMPLETIME_DEFAULT };
  unsigned i, sum = 0;
  hadc = (ADC_HandleTypeDef){ .Instance = ADC1 };
  if (HAL_ADC_Init(&hadc) != HAL_OK || HAL_ADC_ConfigChannel(&hadc, &cc) != HAL_OK) return 0;
  for (i = 0; i < 8; i++) {
    if (HAL_ADC_Start(&hadc) != HAL_OK || HAL_ADC_PollForConversion(&hadc, 50) != HAL_OK) return 0;
    sum += HAL_ADC_GetValue(&hadc);
  }
  return sum / 8u;
}
int main(void) {
  SYSCFG_DL_init(); HAL_Init(); HAL_UART_Init(&huart);
  for (;;) {
    unsigned pass = 0, fail = 0, vdda, v25, back, ratio, ratio_back, r0, dac_on, dac_off;
    uint32_t s0 = vref_state();
    HAL_StatusTypeDef st;
    HAL_SYSCFG_DisableVREFBUF();
    vdda = sensor_mean();
    HAL_SYSCFG_VREFBUF_VoltageScalingConfig(SYSCFG_VREFBUF_VOLTAGE_SCALE1);
    st = HAL_SYSCFG_EnableVREFBUF();
    line(1, "scale1_enable_ok_block_ready", st == HAL_OK && DL_VREF_isPowerEnabled(VREF) && DL_VREF_getStatus(VREF) == DL_VREF_CTL1_READY_RDY, (unsigned)st, 0, &pass, &fail);
    HAL_SYSCFG_DisableVREFBUF();
    HAL_SYSCFG_VREFBUF_VoltageScalingConfig(SYSCFG_VREFBUF_VOLTAGE_SCALE0);
    st = HAL_SYSCFG_EnableVREFBUF(); r0 = (st == HAL_ERROR);
    HAL_SYSCFG_VREFBUF_VoltageScalingConfig(SYSCFG_VREFBUF_VOLTAGE_SCALE2);
    st = HAL_SYSCFG_EnableVREFBUF(); r0 &= (st == HAL_ERROR);
    (void)sensor_mean();
    line(2, "scales_2v048_2v9_refused", r0 && mem_ref() == (uint32_t)DL_ADC12_REFERENCE_VOLTAGE_VDDA, (unsigned)r0, (unsigned)mem_ref(), &pass, &fail);
    HAL_SYSCFG_VREFBUF_VoltageScalingConfig(SYSCFG_VREFBUF_VOLTAGE_SCALE1);
    HAL_SYSCFG_EnableVREFBUF();
    v25 = sensor_mean();
    ratio = vdda ? (v25 * 1000u) / vdda : 0u;
    line(3, "raw_ratio_vdda_over_2v5", vdda && v25 && ratio >= 1250u && ratio <= 1390u && mem_ref() == (uint32_t)DL_ADC12_REFERENCE_VOLTAGE_INTREF, ratio, vdda, &pass, &fail);
    dac_on = 1;
#ifdef DAC0_BASE
    DL_DAC12_enablePower(DAC0);
    HAL_SYSCFG_DisableVREFBUF(); HAL_SYSCFG_EnableVREFBUF();
    dac_on = DL_DAC12_getReferenceVoltageSource(DAC0) == DL_DAC12_VREF_SOURCE_VEREFP_VSSA;
#endif
    HAL_SYSCFG_DisableVREFBUF();
    dac_off = 1;
#ifdef DAC0_BASE
    dac_off = DL_DAC12_getReferenceVoltageSource(DAC0) == DL_DAC12_VREF_SOURCE_VDDA_VSSA;
#endif
    back = sensor_mean();
    ratio_back = vdda ? (back * 1000u) / vdda : 0u;
    line(4, "disable_returns_to_vdda", back && mem_ref() == (uint32_t)DL_ADC12_REFERENCE_VOLTAGE_VDDA && ratio_back >= 950u && ratio_back <= 1050u, ratio_back, (unsigned)mem_ref(), &pass, &fail);
    HAL_SYSCFG_VREFBUF_VoltageScalingConfig(SYSCFG_VREFBUF_VOLTAGE_SCALE1);
    HAL_SYSCFG_EnableVREFBUF(); (void)sensor_mean();
#ifdef FR_BOARD_C1104                                  /* no VREF+ pad on this chip: ST's HIGH_IMPEDANCE_ENABLE is a compile error here (README), so the check is skipped */
    r0 = 1;
#else
    HAL_SYSCFG_VREFBUF_HighImpedanceConfig(SYSCFG_VREFBUF_HIGH_IMPEDANCE_ENABLE);
    r0 = mem_ref() == (uint32_t)DL_ADC12_REFERENCE_VOLTAGE_EXTREF;
#endif
    HAL_SYSCFG_VREFBUF_HighImpedanceConfig(SYSCFG_VREFBUF_HIGH_IMPEDANCE_DISABLE);
    line(5, "high_impedance_selects_pad", r0 && mem_ref() == (uint32_t)DL_ADC12_REFERENCE_VOLTAGE_INTREF, (unsigned)r0, (unsigned)mem_ref(), &pass, &fail);
    { uint32_t m0 = mem_ref(); HAL_SYSCFG_VREFBUF_TrimmingConfig(8); line(6, "trim_changes_nothing", mem_ref() == m0, (unsigned)m0, (unsigned)mem_ref(), &pass, &fail); }
    line(7, "dac_source_pad_then_vdda", dac_on && dac_off, (unsigned)dac_on, (unsigned)dac_off, &pass, &fail);   /* 1 1 on a chip with no DAC */
    HAL_SYSCFG_DisableVREFBUF();
    { uint32_t s1 = vref_state(); HAL_RCCEx_EnableMSIPLLMode(); HAL_RCCEx_DisableMSIPLLMode(); line(8, "msi_pll_calls_change_nothing", vref_state() == s1, (unsigned)s1, (unsigned)vref_state(), &pass, &fail); }
    (void)s0;
    { char l[60]; snprintf(l, sizeof l, "VBUF DONE pass=%u fail=%u\r\n", pass, fail); say(l); }
    HAL_Delay(2000);
  }
}
