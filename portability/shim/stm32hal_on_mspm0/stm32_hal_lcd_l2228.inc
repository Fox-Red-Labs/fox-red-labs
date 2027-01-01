/* LP-MSPM0L2228: ST's LCD calls on the chip's segment LCD controller, which drives the LaunchPad kit's six-character glass (included by stm32_hal_compat.c).
 * Wiring is SysConfig's (boards/mspm0l2228/lcd.syscfg: COM0 to COM3 on PB24 to PB27, 28 segment lines, 1/4 duty, LFCLK from the crystal): the program calls
 * SYSCFG_DL_init() first, as for every layer program, so duty, bias, frame rate and pin routing come from that file and ST's Init fields are accepted, not applied.
 * The controller's memory holds one nibble of COM bits for each segment line (two lines per byte); ST's RAM register r holds the segment bits of COM r/2, segments 0 to 31
 * for even r and 32 to 63 for odd r. HAL_LCD_Write moves those bits into the nibbles. The controller shows its memory at once: UpdateDisplayRequest has nothing to wait for. */
#include "stm32_hal_lcd_l2228_glyphs.h"
#define FR_LCD_MEM_BYTES 30u
__weak void HAL_LCD_MspInit(LCD_HandleTypeDef *h) { (void)h; }
__weak void HAL_LCD_MspDeInit(LCD_HandleTypeDef *h) { (void)h; }
HAL_StatusTypeDef HAL_LCD_Init(LCD_HandleTypeDef *h) {
  if (!h || h->Instance != LCD) return HAL_ERROR;
  if (h->State == HAL_LCD_STATE_RESET) { h->Lock = HAL_UNLOCKED; HAL_LCD_MspInit(h); }
  DL_LCD_enablePower(LCD); delay_cycles(FR_PWREN_CYCLES); DL_LCD_enable(LCD);         /* SysConfig already did this; a program that skipped SYSCFG_DL_init still gets a running controller (no pin routing then) */
  h->State = HAL_LCD_STATE_READY; h->ErrorCode = 0; return HAL_OK;
}
HAL_StatusTypeDef HAL_LCD_DeInit(LCD_HandleTypeDef *h) { if (!h) return HAL_ERROR; DL_LCD_disable(LCD); HAL_LCD_MspDeInit(h); h->State = HAL_LCD_STATE_RESET; return HAL_OK; }
static void lcd_line_set(unsigned line, unsigned com, unsigned on) {
  unsigned idx = line / 2u, sh = (line & 1u) ? 4u : 0u, bit = 1u << (com + sh);
  if (idx >= FR_LCD_MEM_BYTES || com > 3u) return;
  uint32_t m = DL_LCD_getMemory(LCD, idx); m = on ? (m | bit) : (m & ~bit); DL_LCD_writeMemory(LCD, idx, (uint8_t)m);
}
HAL_StatusTypeDef HAL_LCD_Write(LCD_HandleTypeDef *h, uint32_t reg, uint32_t mask, uint32_t data) {
  if (!h || h->State != HAL_LCD_STATE_READY || reg > 7u) return HAL_ERROR;  /* 1/4 duty: COM0 to COM3 = registers 0 to 7; 8 to 15 would be COM4 to COM7, which this glass does not have */
  unsigned com = reg >> 1, base = (reg & 1u) ? 32u : 0u;
  for (unsigned b = 0; b < 32u; b++) if ((mask >> b) & 1u) lcd_line_set(base + b, com, (data >> b) & 1u);
  return HAL_OK;
}
HAL_StatusTypeDef HAL_LCD_Clear(LCD_HandleTypeDef *h) { if (!h || h->State != HAL_LCD_STATE_READY) return HAL_ERROR; DL_LCD_clearAllMemoryRegs(LCD); return HAL_OK; }
HAL_StatusTypeDef HAL_LCD_UpdateDisplayRequest(LCD_HandleTypeDef *h) { if (!h || h->State != HAL_LCD_STATE_READY) return HAL_ERROR; return HAL_OK; }
HAL_LCD_StateTypeDef HAL_LCD_GetState(LCD_HandleTypeDef *h) { return h->State; }
uint32_t HAL_LCD_GetError(LCD_HandleTypeDef *h) { return h->ErrorCode; }
uint32_t fr_lcd_read_line(unsigned line) { unsigned idx = line / 2u; if (idx >= FR_LCD_MEM_BYTES) return 0; uint32_t m = DL_LCD_getMemory(LCD, idx); return (line & 1u) ? (m >> 4) & 0xFu : m & 0xFu; }
/* the six positions of the glass: four segment lines each (from the board's example, glyph table in stm32_hal_lcd_l2228_glyphs.h) */
static const uint8_t lcd_pos[6][4] = { { 58, 57, 56, 55 }, { 36, 37, 38, 18 }, { 19, 20, 23, 39 }, { 40, 41, 54, 53 }, { 52, 51, 50, 49 }, { 48, 47, 46, 45 } };
void fr_lcd_putchar(unsigned position, char ch) {
  if (position < 1u || position > 6u) return;
  int g = (ch >= '0' && ch <= '9') ? ch - '0' : (ch >= 'A' && ch <= 'Z') ? ch - 'A' + 10 : (ch >= 'a' && ch <= 'z') ? ch - 'a' + 10 : -1;
  for (unsigned k = 0; k < 4u; k++) {
    unsigned line = lcd_pos[position - 1u][k], nib = g < 0 ? 0u : FR_LCD_GLYPH[g][k];
    for (unsigned c = 0; c < 4u; c++) lcd_line_set(line, c, (nib >> c) & 1u);
  }
}
void fr_lcd_puts(const char *s) { for (unsigned i = 0; i < 6u; i++) fr_lcd_putchar(i + 1u, *s ? *s++ : ' '); }
