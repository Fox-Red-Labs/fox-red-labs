/* ST's LCD HAL names (STM32L0, L1, L4, U5 form) for the LP-MSPM0L2228's segment LCD controller. Bodies: stm32_hal_lcd_l2228.inc. */
#ifndef STM32_HAL_LCD_L2228_H
#define STM32_HAL_LCD_L2228_H
typedef LCD_Regs LCD_TypeDef;
typedef struct { uint32_t Prescaler, Divider, Duty, Bias, VoltageSource, Contrast, DeadTime, PulseOnDuration, HighDrive, BlinkMode, BlinkFrequency, MuxSegment; } LCD_InitTypeDef;
typedef enum { HAL_LCD_STATE_RESET = 0, HAL_LCD_STATE_READY = 1, HAL_LCD_STATE_BUSY = 2, HAL_LCD_STATE_TIMEOUT = 3, HAL_LCD_STATE_ERROR = 4 } HAL_LCD_StateTypeDef;
typedef struct __LCD_HandleTypeDef { LCD_TypeDef *Instance; LCD_InitTypeDef Init; HAL_LockTypeDef Lock; volatile HAL_LCD_StateTypeDef State; volatile uint32_t ErrorCode; } LCD_HandleTypeDef;
#ifndef LCD_RAM_REGISTER0
#define LCD_RAM_REGISTER0 0u
#define LCD_RAM_REGISTER1 1u
#define LCD_RAM_REGISTER2 2u
#define LCD_RAM_REGISTER3 3u
#define LCD_RAM_REGISTER4 4u
#define LCD_RAM_REGISTER5 5u
#define LCD_RAM_REGISTER6 6u
#define LCD_RAM_REGISTER7 7u
#define LCD_RAM_REGISTER8 8u
#define LCD_RAM_REGISTER9 9u
#define LCD_RAM_REGISTER10 10u
#define LCD_RAM_REGISTER11 11u
#define LCD_RAM_REGISTER12 12u
#define LCD_RAM_REGISTER13 13u
#define LCD_RAM_REGISTER14 14u
#define LCD_RAM_REGISTER15 15u
#endif
HAL_StatusTypeDef HAL_LCD_Init(LCD_HandleTypeDef *h);
HAL_StatusTypeDef HAL_LCD_DeInit(LCD_HandleTypeDef *h);
void HAL_LCD_MspInit(LCD_HandleTypeDef *h);
void HAL_LCD_MspDeInit(LCD_HandleTypeDef *h);
HAL_StatusTypeDef HAL_LCD_Write(LCD_HandleTypeDef *h, uint32_t RAMRegisterIndex, uint32_t RAMRegisterMask, uint32_t Data);
HAL_StatusTypeDef HAL_LCD_Clear(LCD_HandleTypeDef *h);
HAL_StatusTypeDef HAL_LCD_UpdateDisplayRequest(LCD_HandleTypeDef *h);
HAL_LCD_StateTypeDef HAL_LCD_GetState(LCD_HandleTypeDef *h);
uint32_t HAL_LCD_GetError(LCD_HandleTypeDef *h);
/* the board's glass: six character positions of four segment lines each (the layer's own helper, not ST's) */
void fr_lcd_putchar(unsigned position, char ch);       /* position 1 to 6; digits, letters (any case) and blank */
void fr_lcd_puts(const char *s);                       /* up to six characters from position 1 */
uint32_t fr_lcd_read_line(unsigned segment_line);      /* the four COM bits of one segment line, read back from the controller's memory */
#endif
