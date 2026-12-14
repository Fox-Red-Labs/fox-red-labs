/* LP-MSPM0L2228: which clock really feeds the SPI block. The internal loopback sends bursts of four bytes (the transmit FIFO's depth) at several
 * serial-clock dividers and times them on a timer clocked from the 32.768 kHz crystal. Burst time = fixed overhead + bits * 2 * (SCR + 1) / f_spi, so the
 * slope between two dividers gives f_spi without the software overhead of a byte-by-byte loop. Also prints the clock-tree registers the numbers rest on.
 * Rows: "S<n> <row> PASS|FAIL <detail>". Build: BOARD=mspm0l2228 build.sh clk_spi_slope_l2228 boards/mspm0l2228/selftest.syscfg test/clk_spi_slope_l2228.c -DUSE_HAL_DRIVER -DFR_SPI_INTERNAL_LOOPBACK */
#include <stdio.h>
#include "ti_msp_dl_config.h"

static UART_HandleTypeDef huart = { .Instance = USART1, .Init = { 115200, UART_WORDLENGTH_8B, UART_STOPBITS_1, UART_PARITY_NONE, UART_MODE_TX_RX, 0, 0 } };
static void out(const char *s) { HAL_UART_Transmit(&huart, (const uint8_t *)s, (uint16_t)strlen(s), 1000); }
static char line[240];
/* results for the debugger: res[0] MCLKCFG, [1] SYSOSCCFG, [2] CLKSEL, [3] CLKDIV, [4] SCR set by ST's prescaler 64, [5..8] burst us at SCR 7,15,31,63, [9] Hz from slope 15 to 63, [10] Hz from slope 7 to 31, [11] fr_clk.ulp, [12] fr_clk.mclk, [15] 0xD0E when done */
volatile uint32_t spi_res[16];
#define SAY(...) do { snprintf(line, sizeof line, __VA_ARGS__); out(line); } while (0)
static void ref_start(void) {
  DL_Timer_reset(TIMG0); DL_Timer_enablePower(TIMG0); delay_cycles(64);
  DL_Timer_ClockConfig cc = { .clockSel = DL_TIMER_CLOCK_LFCLK, .divideRatio = DL_TIMER_CLOCK_DIVIDE_1, .prescale = 0 };
  DL_Timer_setClockConfig(TIMG0, &cc);
  DL_Timer_TimerConfig tc = { .timerMode = DL_TIMER_TIMER_MODE_PERIODIC, .period = 0xFFFF, .startTimer = DL_TIMER_START };
  DL_Timer_initTimerMode(TIMG0, &tc); DL_Timer_enableClock(TIMG0);
}
static uint32_t ref_now(void) { return (0xFFFFu - DL_Timer_getTimerCount(TIMG0)) & 0xFFFFu; }
static uint32_t ref_us(uint32_t a, uint32_t b) { return (uint32_t)((((b - a) & 0xFFFFu) * 1000000ull) / 32768u); }

/* time for reps bursts of four 8-bit frames at divider scr; the divider is written with the block disabled */
static uint32_t burst_us(uint32_t scr, uint32_t reps, int wide) {
  DL_SPI_disable(FR_DLSPI(SPI1)); DL_SPI_setDataSize(FR_DLSPI(SPI1), wide ? DL_SPI_DATA_SIZE_16 : DL_SPI_DATA_SIZE_8); DL_SPI_setBitRateSerialClockDivider(FR_DLSPI(SPI1), scr); DL_SPI_enable(FR_DLSPI(SPI1));
  uint32_t a = ref_now();
  for (uint32_t r = 0; r < reps; r++) {
    for (int k = 0; k < 4; k++) DL_SPI_transmitData16(FR_DLSPI(SPI1), 0xA5A5);
    for (int k = 0; k < 4; k++) { while (DL_SPI_isRXFIFOEmpty(FR_DLSPI(SPI1))) { } (void)DL_SPI_receiveData16(FR_DLSPI(SPI1)); }
    while (DL_SPI_isBusy(FR_DLSPI(SPI1))) { }
  }
  return ref_us(a, ref_now());
}
int main(void) {
  SYSCFG_DL_init(); HAL_Init(); HAL_UART_Init(&huart); ref_start();
  SAY("\r\nBOOT stm32-hal-clock-spi-slope l2228\r\n");
  static SPI_HandleTypeDef hs = { .Instance = SPI1, .Init = { SPI_MODE_MASTER, 0, 8, 0, 0, 0, SPI_BAUDRATEPRESCALER_64, 0 } };
  HAL_SPI_Init(&hs);
  SAY("S0 regs MCLKCFG %x SYSOSCCFG %x CLKSEL(SPI1) %x CLKDIV(SPI1) %x SCR %d; layer: mclk %d ulp %d\r\n",
      (int)SYSCTL->SOCLOCK.MCLKCFG, (int)SYSCTL->SOCLOCK.SYSOSCCFG, (int)FR_DLSPI(SPI1)->CLKSEL, (int)FR_DLSPI(SPI1)->CLKDIV,
      (int)DL_SPI_getBitRateSerialClockDivider(FR_DLSPI(SPI1)), (int)fr_clk.mclk, (int)fr_clk.ulp);
  spi_res[0] = SYSCTL->SOCLOCK.MCLKCFG; spi_res[1] = SYSCTL->SOCLOCK.SYSOSCCFG; spi_res[2] = FR_DLSPI(SPI1)->CLKSEL; spi_res[3] = FR_DLSPI(SPI1)->CLKDIV; spi_res[4] = DL_SPI_getBitRateSerialClockDivider(FR_DLSPI(SPI1)); spi_res[11] = fr_clk.ulp; spi_res[12] = fr_clk.mclk;
  static const uint32_t scr[4] = { 7, 15, 31, 63 };
  uint32_t t[4];
  for (int i = 0; i < 4; i++) { t[i] = burst_us(scr[i], 400, 0); spi_res[5 + i] = t[i]; SAY("S1 burst scr %d: 400 bursts of 32 bits in %d us\r\n", (int)scr[i], (int)t[i]); }
  /* 16-bit frames at SCR 31 and 63: the extra 8 bits per frame cost 2 * 4 * 8 half periods per burst, which fixes the clock whatever the gaps between frames are */
  { uint32_t w31 = burst_us(31, 400, 1), w63 = burst_us(63, 400, 1); spi_res[13] = w31; spi_res[14] = w63; }
  /* slope: extra time per extra serial-clock half period between SCR 15 and SCR 63: 400 * 32 bits * 2 * 48 half periods */
  uint64_t dt = t[3] - t[1], half = 400ull * 32u * 2u * (scr[3] - scr[1]);
  uint32_t f = dt ? (uint32_t)(half * 1000000ull / dt) : 0;                   /* Hz of the clock the divider divides */
  uint64_t dt2 = t[2] - t[0], half2 = 400ull * 32u * 2u * (scr[2] - scr[0]);
  uint32_t f2 = dt2 ? (uint32_t)(half2 * 1000000ull / dt2) : 0;
  int ok = f > 30000000u && f < 34000000u && f2 > 30000000u && f2 < 34000000u;
  spi_res[9] = f; spi_res[10] = f2; spi_res[15] = 0xD0E;
  SAY("S2 spi.clock_from_slope %s slope SCR15 to 63: %d Hz; SCR 7 to 31: %d Hz (layer believes ULPCLK %d)\r\n", ok ? "PASS" : "FAIL", (int)f, (int)f2, (int)fr_clk.ulp);
  uint32_t overhead = t[1] > (uint32_t)(400ull * 32u * 2u * (scr[1] + 1u) * 1000000ull / (f ? f : 1)) ? t[1] - (uint32_t)(400ull * 32u * 2u * (scr[1] + 1u) * 1000000ull / (f ? f : 1)) : 0;
  SAY("S3 overhead per 4-byte burst at SCR 15 beyond the wire time: %d us\r\n", (int)(overhead / 400u));
  for (;;) { HAL_Delay(2000); SAY("DONE\r\n"); }
}
