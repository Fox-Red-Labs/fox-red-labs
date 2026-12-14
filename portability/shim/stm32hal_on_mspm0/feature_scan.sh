# Sourced by build.sh and by st_middleware/freertos/build_rtos.sh: one list of what the layer compiles only on request.
# fr_feature_scan "<symbol names, one per line>" appends to the FEAT array the -D flags for the on-request code a program's objects call
# (encoder mode, the injected ADC group, VREFBUF, break and lock). port/frl_port.py feature_flags() mirrors this list from call names; a test holds the two together.
fr_feature_scan() {
  if grep -Eq '^HAL_TIM_Encoder_|^fr_tim_counting_down$' <<< "$1"; then FEAT+=(-DFR_WANT_ENC=1); fi
  if grep -Eq '^HAL_ADCEx_Injected' <<< "$1"; then FEAT+=(-DFR_WANT_INJ=1 -DFR_WANT_ADC_IRQ=1); fi
  if grep -Eq '^HAL_SYSCFG_(Enable|Disable)VREFBUF$|^HAL_SYSCFG_VREFBUF_' <<< "$1"; then FEAT+=(-DFR_WANT_VREFBUF=1); fi   # VREFBUF on the internal reference (stm32_hal_vrefbuf.inc)
  if grep -Eq '^HAL_TIMEx_(ConfigBreakDeadTime|PWMN_Start|OCN_Start)$|^fr_tim_moe_enable$' <<< "$1"; then FEAT+=(-DFR_WANT_BRK=1); fi   # break, off-state, lock and the inverted complementary pad (stm32_hal_timex.inc)
}
