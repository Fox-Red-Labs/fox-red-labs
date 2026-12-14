/* Temperature diagnosis on the LP-EM-CC2755P10: reads the BATMON temperature register raw, decodes it by hand, compares with the TI Drivers Temperature driver,
 * prints the FCFG trim word that belongs to the sensor and the supply (BATMON battery code) beside it. One line per second, 20 lines.
 * Build: OUT=<dir> ./build.sh tempdiag boards/cc2755p10/st.syscfg test/tempdiag.c    (needs no wire) */
#include <stdio.h>
#include <string.h>
#include DeviceFamily_constructPath(inc/hw_pmud.h)
#include DeviceFamily_constructPath(inc/hw_fcfg.h)
#include DeviceFamily_constructPath(inc/hw_memmap.h)
#include DeviceFamily_constructPath(inc/hw_types.h)
#ifdef TEMPDIAG_SPIN     /* -DTEMPDIAG_SPIN: wait by spinning, so the chip never sleeps (a flash-failure experiment, FAQ "FRL-E033") */
#define WAIT(ms) do { uint32_t t_ = HAL_GetTick(); while ((uint32_t)(HAL_GetTick() - t_) < (ms)) { } } while (0)
#else
#define WAIT(ms) HAL_Delay(ms)
#endif
static UART_HandleTypeDef huart = { .Instance = USART2, .Init = { 115200, UART_WORDLENGTH_8B, UART_STOPBITS_1, UART_PARITY_NONE, UART_MODE_TX_RX, 0, 0 } };
static void out(const char *s) { HAL_UART_Transmit(&huart, (const uint8_t *)s, (uint16_t)strlen(s), 1000); }
int main(void) {
  HAL_Init(); HAL_UART_Init(&huart);
  char l[220]; out("\r\nBOOT tempdiag\r\n");
  fr_temp_c();                                                   /* Temperature_init: waits for the first BATMON measurement */
  uint32_t d125 = fcfg->appTrims.cc27xx.misc0.batMonTempSenseDelta125;
  snprintf(l, sizeof l, "FCFG batMonTempSenseDelta125=%lu auxTempSens30C=%u\r\n", (unsigned long)d125, (unsigned)fcfg->appTrims.cc27xx.auxTempSens.auxTempSens30C); out(l);
  for (int i = 0; i < 20; i++) {
    uint32_t raw = HWREG(PMUD_BASE + PMUD_O_TEMP), bat = HWREG(PMUD_BASE + PMUD_O_BAT);
    int32_t code = (int32_t)((raw & (PMUD_TEMP_INT_M | PMUD_TEMP_FRAC_M)) >> PMUD_TEMP_FRAC_S);
    if (code & (1 << 10)) code |= ~0x7FF;                                  /* 9 bit integer + 2 bit fraction, signed: quarter degrees */
    int c_q = code;                                                         /* quarter degrees of the raw sensor, decoded here by hand; fr_temp_raw_q() is the layer's own decode */
    if (fr_temp_raw_q() != c_q && fr_temp_raw_q() != c_q + 1 && fr_temp_raw_q() != c_q - 1) out("MISMATCH hand decode vs fr_temp_raw_q\r\n");
    int drv = fr_temp_c();
    snprintf(l, sizeof l, "S%d raw=0x%08lx batmon=%d.%02d C driver=%d C pmud.bat=0x%08lx\r\n", i, (unsigned long)raw, c_q / 4, (c_q < 0 ? -c_q : c_q) % 4 * 25, drv, (unsigned long)bat);
    out(l); WAIT(1000);
  }
  out("DONE tempdiag\r\n");
  for (;;) WAIT(1000);
}
