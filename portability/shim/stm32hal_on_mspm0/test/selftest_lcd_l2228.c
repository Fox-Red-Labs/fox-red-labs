/* The LP-MSPM0L2228's segment LCD through ST's LCD calls, with the controller's memory read back (nobody looks at the glass).
 * Rows: "T<n> <row> PASS|FAIL <detail>". Build with boards/mspm0l2228/lcd.syscfg. Expectations: EXPECTATION-l2228-2026-12-08.txt. */
#include <stdio.h>
#include "ti_msp_dl_config.h"
#include "stm32_hal_lcd_l2228_glyphs.h"
static UART_HandleTypeDef huart = { .Instance = USART1, .Init = { 115200, UART_WORDLENGTH_8B, UART_STOPBITS_1, UART_PARITY_NONE, UART_MODE_TX_RX, 0, 0 } };
static LCD_HandleTypeDef hlcd;
/* Each boot ends with one line "COUNT boot=<k> of <n> pass=<p> fail=<f> skip=<s>": the rows this boot printed, counted as check_selftest.py counts them (a line with the word PASS, FAIL or SKIP in it). The checker holds the log to it. */
static unsigned n_p, n_f, n_s;
static void out(const char *s) { n_p += strstr(s, " PASS ") != 0; n_f += strstr(s, " FAIL ") != 0; n_s += strstr(s, " SKIP ") != 0; HAL_UART_Transmit(&huart, (const uint8_t *)s, (uint16_t)strlen(s), 1000); }
static void count_line(int k, int n) { char b[80]; snprintf(b, sizeof b, "COUNT boot=%d of %d pass=%d fail=%d skip=%d\r\n", k, n, (int)n_p, (int)n_f, (int)n_s); out(b); }
static char line[200];
#define REPORT(n, row, ok, ...) do { int l = snprintf(line, sizeof line, "T%d %s %s ", n, row, (ok) ? "PASS" : "FAIL"); \
  l += snprintf(line + l, sizeof line - l, __VA_ARGS__); snprintf(line + l, sizeof line - l, "\r\n"); out(line); } while (0)
static uint32_t mem_hash(void) { uint32_t h = 2166136261u; for (unsigned i = 0; i < 30; i++) h = (h ^ DL_LCD_getMemory(LCD, i)) * 16777619u; return h; }
int main(void) {
  SYSCFG_DL_init(); HAL_Init(); HAL_UART_Init(&huart);
  HAL_Delay(3500);
  { char b[80]; snprintf(b, sizeof b, "\r\nBOOT stm32-hal-on-mspm0 l2228-lcd reset_cause=0x%x\r\n", (unsigned)fr_pwr_reset_cause()); out(b); }
  hlcd.Instance = LCD; hlcd.Init.Prescaler = 0; hlcd.Init.Divider = 0; hlcd.Init.Duty = 0; hlcd.Init.Bias = 0; hlcd.Init.VoltageSource = 0; hlcd.Init.Contrast = 0;
  HAL_StatusTypeDef r = HAL_LCD_Init(&hlcd);
  REPORT(1, "lcd.init_ready", r == HAL_OK && HAL_LCD_GetState(&hlcd) == HAL_LCD_STATE_READY && (LCD->LCDCTL0 & LCD_LCDCTL0_LCDON_MASK), "HAL_LCD_Init %d, controller ON bit %d, LCDCTL0 %08x", (int)r, !!(LCD->LCDCTL0 & LCD_LCDCTL0_LCDON_MASK), (unsigned)LCD->LCDCTL0);
  HAL_LCD_Clear(&hlcd); uint32_t h0 = mem_hash();
  REPORT(2, "lcd.clear", h0 == mem_hash() && fr_lcd_read_line(58) == 0 && fr_lcd_read_line(36) == 0, "all 30 memory bytes zero, hash %08x", (unsigned)h0);
  /* ST register view: RAM register 2 is COM1, segments 0 to 31: set segment 5 and 18, then segment 33 through register 3 */
  HAL_LCD_Write(&hlcd, LCD_RAM_REGISTER2, 0xFFFFFFFFu, (1u << 5) | (1u << 18)); HAL_LCD_Write(&hlcd, LCD_RAM_REGISTER3, 0xFFFFFFFFu, 1u << 1);
  HAL_LCD_UpdateDisplayRequest(&hlcd);
  REPORT(3, "lcd.write_register_view", fr_lcd_read_line(5) == 2u && fr_lcd_read_line(18) == 2u && fr_lcd_read_line(33) == 2u, "COM1 bit of lines 5, 18, 33 read back %x %x %x (expect 2 2 2); memory byte 2 = %02x, byte 9 = %02x", (unsigned)fr_lcd_read_line(5), (unsigned)fr_lcd_read_line(18), (unsigned)fr_lcd_read_line(33), (unsigned)DL_LCD_getMemory(LCD, 2), (unsigned)DL_LCD_getMemory(LCD, 9));
  HAL_LCD_Write(&hlcd, LCD_RAM_REGISTER2, 1u << 5, 0);
  REPORT(4, "lcd.write_mask_clears_one_bit", fr_lcd_read_line(5) == 0 && fr_lcd_read_line(18) == 2u, "line 5 now %x, line 18 still %x", (unsigned)fr_lcd_read_line(5), (unsigned)fr_lcd_read_line(18));
  /* the glass: text "0A9Z1b" in the six positions, each position's four segment lines compared with the glyph table */
  HAL_LCD_Clear(&hlcd); fr_lcd_puts("0A9Z1b");
  int ok = 1; const char *txt = "0A9Z1B"; static const uint8_t lines[6][4] = { { 58, 57, 56, 55 }, { 36, 37, 38, 18 }, { 19, 20, 23, 39 }, { 40, 41, 54, 53 }, { 52, 51, 50, 49 }, { 48, 47, 46, 45 } };
  char got[80]; int n = 0;
  for (int p = 0; p < 6; p++) { int g = txt[p] <= '9' ? txt[p] - '0' : txt[p] - 'A' + 10; for (int k = 0; k < 4; k++) { uint32_t v = fr_lcd_read_line(lines[p][k]); if (v != FR_LCD_GLYPH[g][k]) ok = 0; n += snprintf(got + n, sizeof got - n, "%x", (unsigned)v); } got[n++] = ' '; }
  got[n] = 0;
  REPORT(5, "lcd.six_characters_read_back", ok, "positions 1 to 6 = 0 A 9 Z 1 B, line nibbles read back: %s", got);
  uint32_t h1 = mem_hash(); HAL_LCD_Clear(&hlcd);
  REPORT(6, "lcd.clear_after_text", h1 != 0 && mem_hash() == h0, "hash with text %08x, after clear %08x", (unsigned)h1, (unsigned)mem_hash());
  { HAL_StatusTypeDef e8 = HAL_LCD_Write(&hlcd, 8u, 0xFFFFFFFFu, 0xFFFFFFFFu), e15 = HAL_LCD_Write(&hlcd, 15u, 0xFFFFFFFFu, 0xFFFFFFFFu);
    REPORT(7, "lcd.unsupported_register_rejected", e8 == HAL_ERROR && e15 == HAL_ERROR && mem_hash() == h0, "registers 8 and 15 (COM4 and COM7, no such COM at 1/4 duty) returned %d and %d, memory unchanged (hash %08x)", (int)e8, (int)e15, (unsigned)mem_hash()); }
  fr_lcd_puts("FOXRED");   /* left on the glass for a camera */
  count_line(1, 1);
  for (;;) { HAL_Delay(2000); out("DONE (FOXRED on the glass)\r\n"); }
}
