/* main.c: the side-by-side proof application for the NUCLEO-G071RB, written against ST's HAL.
 *
 * It probes an SSD1306 OLED at 0x3C on I2C1, draws a fixed test card plus a frame counter, runs 100 full-screen updates and prints
 * lines that start with "SBS" so two boards running the same source can be compared line by line (see test/side_by_side/WIRING.md in the
 * layer folder). Nothing here depends on the board it runs on. If no OLED answers it says so and keeps running.
 */
#include "main.h"
#include <stdio.h>
#include <string.h>
#include "ssd1306.h"
#include "ssd1306_fonts.h"

I2C_HandleTypeDef hi2c1;
UART_HandleTypeDef huart2;

void SystemClock_Config(void);
static void MX_GPIO_Init(void);
static void MX_USART2_UART_Init(void);
static void MX_I2C1_Init(void);

/* The assemble script appends this one getter to the library's source: the frame buffer is a file-scope static in it. */
const uint8_t *ssd1306_GetBuffer(void);

#define SBS_FRAMES   100u
#define SBS_ADDR     (0x3C << 1)
#define SBS_BUF_SIZE (SSD1306_WIDTH * SSD1306_HEIGHT / 8)

static volatile uint32_t button_presses;

/* printf goes to the Nucleo's virtual COM port (USART2 on PA2 and PA3) */
int _write(int file, char *ptr, int len)
{
  (void)file;
  if (HAL_UART_Transmit(&huart2, (uint8_t *)ptr, (uint16_t)len, HAL_MAX_DELAY) != HAL_OK)
  {
    return -1;
  }
  return len;
}

/* FNV-1a over the frame buffer: the same bytes give the same number on every board */
static uint32_t fnv1a(const uint8_t *p, uint32_t n)
{
  uint32_t h = 2166136261u;
  while (n--)
  {
    h ^= *p++;
    h *= 16777619u;
  }
  return h;
}

static void draw_card(uint32_t frame)
{
  char num[8];
  ssd1306_Fill(Black);
  ssd1306_SetCursor(0, 0);
  ssd1306_WriteString("SIDE BY SIDE", Font_7x10, White);
  ssd1306_SetCursor(0, 12);
  ssd1306_WriteString("SSD1306 128x64 I2C", Font_6x8, White);
  ssd1306_SetCursor(0, 22);
  ssd1306_WriteString("ABCDEFGHIJKLMNOPQRS", Font_6x8, White);
  ssd1306_SetCursor(0, 32);
  ssd1306_WriteString("0123456789 +-*/=%", Font_6x8, White);
  ssd1306_Line(0, 42, 127, 42, White);
  ssd1306_DrawRectangle(0, 44, 38, 63, White);
  ssd1306_FillRectangle(4, 48, 16, 59, White);
  ssd1306_DrawCircle(52, 54, 9, White);
  ssd1306_FillCircle(72, 54, 7, White);
  snprintf(num, sizeof(num), "F%03lu", (unsigned long)(frame % 1000u));
  ssd1306_SetCursor(84, 45);
  ssd1306_WriteString(num, Font_11x18, White);
}

/* one update, timed from HAL_GetTick; the library drops the status of each transfer, so the error flag the HAL leaves in the handle is read after it */
static uint32_t update_timed(uint32_t *errors)
{
  uint32_t t0 = HAL_GetTick();
  ssd1306_UpdateScreen();
  uint32_t dt = HAL_GetTick() - t0;
  if (HAL_I2C_GetError(&hi2c1) != HAL_I2C_ERROR_NONE)
  {
    (*errors)++;
    hi2c1.ErrorCode = HAL_I2C_ERROR_NONE;
  }
  return dt;
}

int main(void)
{
  HAL_Init();
  SystemClock_Config();
  MX_GPIO_Init();
  MX_USART2_UART_Init();
  MX_I2C1_Init();

  printf("SBS boot side-by-side 1\r\n");
  printf("SBS info hclk=%lu hz\r\n", (unsigned long)HAL_RCC_GetHCLKFreq());

  uint32_t passed = 0, total = 0;
  uint32_t t0 = HAL_GetTick();
  HAL_Delay(10);
  total++; if (HAL_GetTick() - t0 >= 9u) passed++;                      /* the tick runs */

  uint32_t errors = 0;
  int present = (HAL_I2C_IsDeviceReady(&hi2c1, SBS_ADDR, 3, 20) == HAL_OK);
  hi2c1.ErrorCode = HAL_I2C_ERROR_NONE;

  if (!present)
  {
    printf("SBS oled=absent\r\n");
    total++; if (HAL_I2C_GetState(&hi2c1) == HAL_I2C_STATE_READY) passed++;   /* a probe that failed leaves the bus usable */
    total++; if (HAL_I2C_IsDeviceReady(&hi2c1, SBS_ADDR, 1, 20) != HAL_OK) passed++;   /* and fails the same way again */
    printf("SBS %lu of %lu\r\n", (unsigned long)passed, (unsigned long)total);
  }
  else
  {
    uint32_t ms[SBS_FRAMES];
    uint32_t crc1 = 0, crc100 = 0;
    printf("SBS oled=present addr=0x3C\r\n");
    ssd1306_Init();
    total++; if (ssd1306_GetDisplayOn() == 1) passed++;
    for (uint32_t f = 1; f <= SBS_FRAMES; f++)
    {
      draw_card(f);
      uint32_t crc = fnv1a(ssd1306_GetBuffer(), SBS_BUF_SIZE);
      ms[f - 1] = update_timed(&errors);
      if (f == 1) crc1 = crc;
      if (f == 100) crc100 = crc;
      if (f == 1 || f == 10 || f == 50 || f == 100)
      {
        printf("SBS crc frame=%lu 0x%08lX\r\n", (unsigned long)f, (unsigned long)crc);
      }
    }
    uint32_t mn, mx;
    for (uint32_t i = 1; i < SBS_FRAMES; i++)       /* insertion sort for the median */
    {
      uint32_t v = ms[i], j = i;
      while (j > 0 && ms[j - 1] > v) { ms[j] = ms[j - 1]; j--; }
      ms[j] = v;
    }
    mn = ms[0]; mx = ms[SBS_FRAMES - 1];
    uint32_t med = (ms[SBS_FRAMES / 2 - 1] + ms[SBS_FRAMES / 2]) / 2u;
    printf("SBS ms min=%lu med=%lu max=%lu\r\n", (unsigned long)mn, (unsigned long)med, (unsigned long)mx);
    printf("SBS i2cerr=%lu\r\n", (unsigned long)errors);
    total++; passed++;                                                   /* all 100 updates returned */
    total++; if (errors == 0) passed++;
    total++; if (crc1 != crc100) passed++;                               /* the counter changed the picture */
    total++; if (med >= 1u && med <= 200u) passed++;
    total++; if (HAL_I2C_IsDeviceReady(&hi2c1, SBS_ADDR, 1, 20) == HAL_OK) passed++;   /* still answering after 100 frames */
    printf("SBS %lu of %lu\r\n", (unsigned long)passed, (unsigned long)total);
  }

  /* slow loop so a camera can photograph the screen */
  uint32_t frame = SBS_FRAMES, last = HAL_GetTick(), beats = 0;
  uint32_t seen = 0;
  while (1)
  {
    if (HAL_GetTick() - last >= 1000u)
    {
      last = HAL_GetTick();
      HAL_GPIO_TogglePin(LD4_GPIO_Port, LD4_Pin);
      beats++;
      if (present)
      {
        draw_card(++frame);
        ssd1306_UpdateScreen();
      }
      if (beats % 5u == 0u)
      {
        printf("SBS alive %lu\r\n", (unsigned long)beats);
      }
    }
    if (button_presses != seen)
    {
      seen = button_presses;
      printf("SBS button %lu\r\n", (unsigned long)seen);
    }
  }
}

void SystemClock_Config(void)
{
  RCC_OscInitTypeDef RCC_OscInitStruct = {0};
  RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};

  HAL_PWREx_ControlVoltageScaling(PWR_REGULATOR_VOLTAGE_SCALE1);

  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSI;
  RCC_OscInitStruct.HSIState = RCC_HSI_ON;
  RCC_OscInitStruct.HSIDiv = RCC_HSI_DIV1;
  RCC_OscInitStruct.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
  RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSI;
  RCC_OscInitStruct.PLL.PLLM = RCC_PLLM_DIV1;
  RCC_OscInitStruct.PLL.PLLN = 8;
  RCC_OscInitStruct.PLL.PLLP = RCC_PLLP_DIV2;
  RCC_OscInitStruct.PLL.PLLQ = RCC_PLLQ_DIV2;
  RCC_OscInitStruct.PLL.PLLR = RCC_PLLR_DIV2;
  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
  {
    Error_Handler();
  }

  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_SYSCLK | RCC_CLOCKTYPE_PCLK1;
  RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
  RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
  RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV1;
  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_2) != HAL_OK)
  {
    Error_Handler();
  }
}

static void MX_I2C1_Init(void)
{
  hi2c1.Instance = I2C1;
  hi2c1.Init.Timing = 0x10C2202E;   /* 400 kHz at a 64 MHz kernel clock: PRESC 1, SCLDEL 12, SDADEL 2, SCLH 32, SCLL 46 (RM0444 formulas) */
  hi2c1.Init.OwnAddress1 = 0;
  hi2c1.Init.AddressingMode = I2C_ADDRESSINGMODE_7BIT;
  hi2c1.Init.DualAddressMode = I2C_DUALADDRESS_DISABLE;
  hi2c1.Init.OwnAddress2 = 0;
  hi2c1.Init.OwnAddress2Masks = I2C_OA2_NOMASK;
  hi2c1.Init.GeneralCallMode = I2C_GENERALCALL_DISABLE;
  hi2c1.Init.NoStretchMode = I2C_NOSTRETCH_DISABLE;
  if (HAL_I2C_Init(&hi2c1) != HAL_OK)
  {
    Error_Handler();
  }
  if (HAL_I2CEx_ConfigAnalogFilter(&hi2c1, I2C_ANALOGFILTER_ENABLE) != HAL_OK)
  {
    Error_Handler();
  }
  if (HAL_I2CEx_ConfigDigitalFilter(&hi2c1, 0) != HAL_OK)
  {
    Error_Handler();
  }
}

static void MX_USART2_UART_Init(void)
{
  huart2.Instance = USART2;
  huart2.Init.BaudRate = 115200;
  huart2.Init.WordLength = UART_WORDLENGTH_8B;
  huart2.Init.StopBits = UART_STOPBITS_1;
  huart2.Init.Parity = UART_PARITY_NONE;
  huart2.Init.Mode = UART_MODE_TX_RX;
  huart2.Init.HwFlowCtl = UART_HWCONTROL_NONE;
  huart2.Init.OverSampling = UART_OVERSAMPLING_16;
  huart2.Init.OneBitSampling = UART_ONE_BIT_SAMPLE_DISABLE;
  huart2.Init.ClockPrescaler = UART_PRESCALER_DIV1;
  huart2.AdvancedInit.AdvFeatureInit = UART_ADVFEATURE_NO_INIT;
  if (HAL_UART_Init(&huart2) != HAL_OK)
  {
    Error_Handler();
  }
  if (HAL_UARTEx_SetTxFifoThreshold(&huart2, UART_TXFIFO_THRESHOLD_1_8) != HAL_OK)
  {
    Error_Handler();
  }
  if (HAL_UARTEx_SetRxFifoThreshold(&huart2, UART_RXFIFO_THRESHOLD_1_8) != HAL_OK)
  {
    Error_Handler();
  }
  if (HAL_UARTEx_DisableFifoMode(&huart2) != HAL_OK)
  {
    Error_Handler();
  }
}

static void MX_GPIO_Init(void)
{
  GPIO_InitTypeDef GPIO_InitStruct = {0};

  __HAL_RCC_GPIOC_CLK_ENABLE();
  __HAL_RCC_GPIOA_CLK_ENABLE();
  __HAL_RCC_GPIOB_CLK_ENABLE();

  HAL_GPIO_WritePin(LD4_GPIO_Port, LD4_Pin, GPIO_PIN_RESET);

  GPIO_InitStruct.Pin = B1_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_IT_FALLING;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  HAL_GPIO_Init(B1_GPIO_Port, &GPIO_InitStruct);

  GPIO_InitStruct.Pin = LD4_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(LD4_GPIO_Port, &GPIO_InitStruct);

  HAL_NVIC_SetPriority(EXTI4_15_IRQn, 0, 0);
  HAL_NVIC_EnableIRQ(EXTI4_15_IRQn);
}

void HAL_GPIO_EXTI_Falling_Callback(uint16_t GPIO_Pin)
{
  if (GPIO_Pin == B1_Pin)
  {
    button_presses++;
  }
}

void Error_Handler(void)
{
  __disable_irq();
  while (1)
  {
  }
}
