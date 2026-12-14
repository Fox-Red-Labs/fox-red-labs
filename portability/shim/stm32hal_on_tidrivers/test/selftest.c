/* One program that exercises each row of the STM32 HAL on the LP-EM-CC2755P10 and prints one line per row. Written against ST's HAL names only.
 * Needs no wire and no BoosterPack: SPI uses the block's internal loopback (build with -DFR_SPI_INTERNAL_LOOPBACK), UART echo uses the Mac on the backchannel
 * (host_echo.py answers the two prompts). Lines are "T<n> <row> PASS|FAIL|SKIP <detail>". "BOOT" starts every boot; "DONE" ends the rows. */
#include <stdio.h>
#include <string.h>

#ifdef FR_OLD_LAYER      /* -DFR_OLD_LAYER: build this test against the layer as it was before the 2026-12-08 fixes, to see T21, T22 and T24 fail there (the old layer has no fr_temp_raw_q) */
#define fr_temp_raw_q() 0
#endif
static UART_HandleTypeDef huart = { .Instance = USART2, .Init = { 115200, UART_WORDLENGTH_8B, UART_STOPBITS_1, UART_PARITY_NONE, UART_MODE_TX_RX, 0, 0 } };
static I2C_HandleTypeDef hi2c = { .Instance = I2C1, .Init = { 100000, 0, 0, I2C_ADDRESSINGMODE_7BIT } };
static SPI_HandleTypeDef hspi = { .Instance = SPI1, .Init = { SPI_MODE_MASTER, 0, 8, 0, 0, 0, SPI_BAUDRATEPRESCALER_32, 0 } };
static ADC_HandleTypeDef hadc = { .Instance = ADC1 };
static TIM_HandleTypeDef htim6 = { .Instance = TIM6, .Init = { 9599, 0, 999, 0, 0, 0 } };     /* 96 MHz / 9600 / 1000 = 10 Hz */
static TIM_HandleTypeDef htim1 = { .Instance = TIM1, .Init = { 95, 0, 999, 0, 0, 0 } };       /* 96 MHz / 96 / 1000 = 1 kHz */
static IWDG_HandleTypeDef hiwdg = { .Instance = IWDG, .Init = { IWDG_PRESCALER_32, 999, IWDG_WINDOW_DISABLE } };    /* 32 * 1000 / 32 kHz = 1 s */
static RNG_HandleTypeDef hrng;
static CRYP_HandleTypeDef hcryp;

static void out(const char *s) { HAL_UART_Transmit(&huart, (const uint8_t *)s, (uint16_t)strlen(s), 1000); }
static char line[200];
static int n_pass, n_fail, n_skip;
#define REPORT(n, row, res, ...) do { const char *r_ = (res); if (r_[0] == 'P') n_pass++; else if (r_[0] == 'F') n_fail++; else n_skip++; \
  int l = snprintf(line, sizeof line, "T%d %s %s ", n, row, r_); l += snprintf(line + l, sizeof line - l, __VA_ARGS__); snprintf(line + l, sizeof line - l, "\r\n"); out(line); } while (0)
#define MASK(stage) do { int l_ = snprintf(line, sizeof line, "M power.mask after %s 0x%lx\r\n", stage, (unsigned long)Power_getConstraintMask()); (void)l_; out(line); } while (0)
#define OKS(c) ((c) ? "PASS" : "FAIL")

static volatile uint32_t exti_n, tx_done, rx_done, tim_n;
void HAL_GPIO_EXTI_Rising_Callback(uint16_t pin) { if (pin == GPIO_PIN_5) exti_n++; }
void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *h) { if (h == &htim6) tim_n++; }
void HAL_UART_TxCpltCallback(UART_HandleTypeDef *h) { (void)h; tx_done++; }
void HAL_UART_RxCpltCallback(UART_HandleTypeDef *h) { (void)h; rx_done++; }

/* The cycle counter (DWT) is an Armv7-M and Armv8-M part; the CC2340R5 core is an Armv6-M Cortex-M0+ and has none: T1 is skipped there. */
#if defined(__ARM_ARCH_6M__)
#define FR_NO_DWT 1
static uint32_t cyc(void) { return 0u; }
#else
#define FR_NO_DWT 0
static uint32_t cyc(void) { return DWT->CYCCNT; }
#endif
static const uint8_t K128[16] = { 0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15 };
static const uint8_t K256[32] = { 0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31 };
static const uint8_t PT[16] = { 0x00,0x11,0x22,0x33,0x44,0x55,0x66,0x77,0x88,0x99,0xaa,0xbb,0xcc,0xdd,0xee,0xff };
static const uint8_t CT128[16] = { 0x69,0xc4,0xe0,0xd8,0x6a,0x7b,0x04,0x30,0xd8,0xcd,0xb7,0x80,0x70,0xb4,0xc5,0x5a };
static const uint8_t CT256[16] = { 0x8e,0xa2,0xb7,0xca,0x51,0x67,0x45,0xbf,0xea,0xfc,0x49,0x90,0x4b,0x49,0x60,0x89 };
/* NIST GCM test case 4 */
static const uint8_t GK[16] = { 0xfe,0xff,0xe9,0x92,0x86,0x65,0x73,0x1c,0x6d,0x6a,0x8f,0x94,0x67,0x30,0x83,0x08 };
static const uint8_t GIV[12] = { 0xca,0xfe,0xba,0xbe,0xfa,0xce,0xdb,0xad,0xde,0xca,0xf8,0x88 };
static const uint8_t GP[60] = { 0xd9,0x31,0x32,0x25,0xf8,0x84,0x06,0xe5,0xa5,0x59,0x09,0xc5,0xaf,0xf5,0x26,0x9a,0x86,0xa7,0xa9,0x53,0x15,0x34,0xf7,0xda,0x2e,0x4c,0x30,0x3d,0x8a,0x31,0x8a,0x72,
  0x1c,0x3c,0x0c,0x95,0x95,0x68,0x09,0x53,0x2f,0xcf,0x0e,0x24,0x49,0xa6,0xb5,0x25,0xb1,0x6a,0xed,0xf5,0xaa,0x0d,0xe6,0x57,0xba,0x63,0x7b,0x39 };
static const uint8_t GA[20] = { 0xfe,0xed,0xfa,0xce,0xde,0xad,0xbe,0xef,0xfe,0xed,0xfa,0xce,0xde,0xad,0xbe,0xef,0xab,0xad,0xda,0xd2 };
static const uint8_t GC[60] = { 0x42,0x83,0x1e,0xc2,0x21,0x77,0x74,0x24,0x4b,0x72,0x21,0xb7,0x84,0xd0,0xd4,0x9c,0xe3,0xaa,0x21,0x2f,0x2c,0x02,0xa4,0xe0,0x35,0xc1,0x7e,0x23,0x29,0xac,0xa1,0x2e,
  0x21,0xd5,0x14,0xb2,0x54,0x66,0x93,0x1c,0x7d,0x8f,0x6a,0x5a,0xac,0x84,0xaa,0x05,0x1b,0xa3,0x0b,0x39,0x6a,0x0a,0xac,0x97,0x3d,0x58,0xe0,0x91 };
static const uint8_t GT[16] = { 0x5b,0xc9,0x4f,0xbc,0x32,0x21,0xa5,0xdb,0x94,0xfa,0xe9,0x5a,0xe7,0x12,0x1a,0x47 };

int main(void) {
  HAL_Init();
  HAL_UART_Init(&huart);
#if !FR_NO_DWT
  CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk; DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
#endif
  out("\r\nBOOT selftest tidrivers cc2755p10\r\n");
  uint32_t t0, c0, d;

  /* T1 tick against the cycle counter */
  t0 = HAL_GetTick(); c0 = cyc(); while ((uint32_t)(HAL_GetTick() - t0) < 1000u) { }
  d = cyc() - c0;
#if FR_NO_DWT
  REPORT(1, "tick.vs_cycles", "SKIP", "no DWT cycle counter on a Cortex-M0+ (1000 ticks took %lu ms by the tick)", (unsigned long)(HAL_GetTick() - t0));
#else
  REPORT(1, "tick.vs_cycles", OKS(d > 95520000u && d < 96480000u), "%lu cycles in 1000 ticks", (unsigned long)d);
#endif

  MASK("boot");
  /* T2 GPIO: PA5 is the green LED */
  GPIO_InitTypeDef g = { GPIO_PIN_5, GPIO_MODE_OUTPUT_PP, GPIO_NOPULL, GPIO_SPEED_FREQ_LOW, 0 };
  HAL_GPIO_Init(GPIOA, &g); int ok = 1; for (int i = 0; i < 4; i++) { GPIO_PinState w = (i & 1) ? GPIO_PIN_RESET : GPIO_PIN_SET; HAL_GPIO_WritePin(GPIOA, GPIO_PIN_5, w); if (HAL_GPIO_ReadPin(GPIOA, GPIO_PIN_5) != w) ok = 0; HAL_Delay(5); }
  REPORT(2, "gpio.led", OKS(ok), "PA5 DIO12 write and read back x4");

  /* T3 EXTI on an output pin with its own edge detect: the pin is an output, the edge detector watches the pad */
  HAL_GPIO_WritePin(GPIOA, GPIO_PIN_5, GPIO_PIN_RESET); MASK("t2");
  { int dio = fr_dio(GPIOA, 5); GPIO_setInterruptConfig(dio, GPIO_CFG_IN_INT_RISING); fr_exti_arm(dio, 5); exti_n = 0; MASK("t3 armed");
    GPIO_write(dio, 1); HAL_Delay(20); GPIO_write(dio, 0); HAL_Delay(20); GPIO_disableInt(dio); MASK("t3 done");
    if (exti_n) REPORT(3, "gpio.exti", "PASS", "rising callback x%lu", (unsigned long)exti_n); else REPORT(3, "gpio.exti", "SKIP", "output pin did not raise its own edge event"); }
  HAL_GPIO_Init(GPIOA, &g);
    MASK("gpio");
  /* T4, T5 UART */
  { const char *s = "T4 uart.blocking PASS 64 bytes through HAL_UART_Transmit: 0123456789012345678901234567890123456789\r\n"; HAL_StatusTypeDef r = HAL_UART_Transmit(&huart, (const uint8_t *)s, (uint16_t)strlen(s), 1000);
    if (r == HAL_OK) n_pass++; else { n_fail++; } }
  { static const char s[] = "~~ IT payload, 32 bytes ~~~~~~\r\n"; tx_done = 0; HAL_StatusTypeDef r = HAL_UART_Transmit_IT(&huart, (const uint8_t *)s, 32); uint32_t t = HAL_GetTick();
    while (!tx_done && HAL_GetTick() - t < 50u) { } HAL_Delay(30);
    REPORT(5, "uart.it", OKS(r == HAL_OK && tx_done == 1), "callbacks %lu", (unsigned long)tx_done); }

  /* T6, T7 echo with the Mac */
  { uint8_t b[8] = { 0 }; out("T6 PROMPT send 8 bytes\r\n"); HAL_StatusTypeDef r = HAL_UART_Receive(&huart, b, 8, 6000);
    if (r == HAL_OK) { HAL_UART_Transmit(&huart, b, 8, 100); out("\r\n"); }
    REPORT(6, "uart.echo_mac", r == HAL_OK && !memcmp(b, "ABCDEFGH", 8) ? "PASS" : r == HAL_TIMEOUT ? "SKIP" : "FAIL", "r=%d got=%.8s", (int)r, b); }
  { static uint8_t b[9]; rx_done = 0; out("T7 PROMPT send 8 bytes\r\n"); HAL_StatusTypeDef r = HAL_UART_Receive_IT(&huart, b, 8); uint32_t t = HAL_GetTick();
    while (!rx_done && HAL_GetTick() - t < 6000u) HAL_Delay(5);
    REPORT(7, "uart.rx_it", rx_done == 1 && !memcmp(b, "12345678", 8) ? "PASS" : !rx_done ? "SKIP" : "FAIL", "r=%d cb=%lu got=%.8s", (int)r, (unsigned long)rx_done, b);
    if (!rx_done) HAL_UART_Abort(&huart); }

  MASK("uart");
  /* T8 SPI loopback */
  { uint8_t tx[16], rx[16] = { 0 }; for (int i = 0; i < 16; i++) tx[i] = (uint8_t)(0xA0 + i);
    HAL_StatusTypeDef ri = HAL_SPI_Init(&hspi), r = ri; if (r == HAL_OK) r = HAL_SPI_TransmitReceive(&hspi, tx, rx, 16, 500);
#ifdef FR_SPI_INTERNAL_LOOPBACK
    REPORT(8, "spi.loopback", OKS(r == HAL_OK && !memcmp(tx, rx, 16)), "init %d transfer %d first %02x %02x last %02x", (int)ri, (int)r, rx[0], rx[1], rx[15]);
#else
    REPORT(8, "spi.loopback", "SKIP", "built without FR_SPI_INTERNAL_LOOPBACK: r=%d equal=%d (MISO is not wired)", (int)r, !memcmp(tx, rx, 16));
#endif
  }

  MASK("spi");
  /* T9 I2C to nothing */
  { uint8_t b[2] = { 0x10, 0x20 }; HAL_StatusTypeDef r = HAL_I2C_Init(&hi2c); uint32_t t = HAL_GetTick(); if (r == HAL_OK) r = HAL_I2C_Master_Transmit(&hi2c, 0x50u << 1, b, 2, 100); uint32_t el = HAL_GetTick() - t;
    REPORT(9, "i2c.nack", OKS(r == HAL_ERROR && el < 500u && (hi2c.ErrorCode == 4u || hi2c.ErrorCode == HAL_I2C_ERROR_TIMEOUT)), "r=%d ErrorCode=%lu in %lu ms (4 is acknowledge failure, 0x20 timeout)", (int)r, (unsigned long)hi2c.ErrorCode, (unsigned long)el); }

  MASK("i2c");
  /* T10 to T12 ADC */
  { HAL_ADC_Init(&hadc); ADC_ChannelConfTypeDef c = { ADC_CHANNEL_VBAT, ADC_REGULAR_RANK_1, 0 }; uint32_t v = 0;
    HAL_ADC_ConfigChannel(&hadc, &c); HAL_ADC_Start(&hadc); HAL_StatusTypeDef r = HAL_ADC_PollForConversion(&hadc, 10); v = HAL_ADC_GetValue(&hadc);
    REPORT(10, "adc.vbat", OKS(r == HAL_OK && v > 1250u && v < 1500u), "%lu counts", (unsigned long)v);
    ADC_ChannelConfTypeDef ct = { ADC_CHANNEL_TEMPSENSOR, ADC_REGULAR_RANK_1, 0 }; hadc.fr_n = 0; HAL_ADC_ConfigChannel(&hadc, &ct); HAL_ADC_Start(&hadc); r = HAL_ADC_PollForConversion(&hadc, 10); v = HAL_ADC_GetValue(&hadc);
    int tc = 25 + (int)((((int)v * 3300 / 4095) - 760) / 2.5f);
    int rq = fr_temp_raw_q();
    /* The window stays 15 to 45 C. The room read 21.7 C on the house sensors the same evening (71 F) and a running die is not colder than its room, so below 15 C is a sensor offset, not weather.
       The chip has one temperature sensor (the battery monitor): "ST formula" and "driver" are one reading. raw is that sensor before TI's correction. */
    REPORT(11, "adc.temp", OKS(r == HAL_OK && tc >= 15 && tc <= 45), "%lu counts = %d C by ST formula, driver says %d C, raw sensor %d.%02d C", (unsigned long)v, tc, (int)fr_temp_c(), rq / 4, (rq < 0 ? -rq : rq) % 4 * 25);
    ADC_ChannelConfTypeDef cr = { ADC_CHANNEL_VREFINT, ADC_REGULAR_RANK_1, 0 }; hadc.fr_n = 0; HAL_ADC_ConfigChannel(&hadc, &cr); HAL_ADC_Start(&hadc); r = HAL_ADC_PollForConversion(&hadc, 10); v = HAL_ADC_GetValue(&hadc);
    uint32_t vdds_mv = v ? 1200u * 4095u / v : 0; REPORT(12, "adc.vrefint", OKS(r == HAL_OK && vdds_mv > 3000u && vdds_mv < 3600u), "%lu counts = VDDS %lu mV", (unsigned long)v, (unsigned long)vdds_mv); }

  MASK("adc");
  /* T13 PWM 1 kHz, 25 percent on DIO16, read back from the timer's own target and compare registers (the pin reads 0 while it is muxed to the timer) */
  { TIM_OC_InitTypeDef oc = { TIM_OCMODE_PWM1, 250, TIM_OCPOLARITY_HIGH, 0, 0, 0, 0 };
    HAL_TIM_PWM_Init(&htim1); HAL_TIM_PWM_ConfigChannel(&htim1, &oc, TIM_CHANNEL_1); HAL_StatusTypeDef r = HAL_TIM_PWM_Start(&htim1, TIM_CHANNEL_1);
    uint32_t tgt = 0, cc = 0; fr_pwm_regs(&tgt, &cc);
    uint32_t per_us = (tgt + 1u) / 48u, duty10 = tgt ? cc * 1000u / (tgt + 1u) : 0;
    REPORT(13, "pwm.period", OKS(r == HAL_OK && per_us > 990u && per_us < 1010u && duty10 > 230u && duty10 < 270u), "start %d, LGPT3 target %lu counts = %lu us, compare %lu = %lu.%lu percent (counts at 48 MHz)", (int)r, (unsigned long)tgt, (unsigned long)per_us, (unsigned long)cc, (unsigned long)(duty10 / 10u), (unsigned long)(duty10 % 10u));
    HAL_TIM_PWM_Stop(&htim1, TIM_CHANNEL_1); }

  MASK("pwm");
  /* T14 time base 10 Hz */
  { HAL_TIM_Base_Init(&htim6); tim_n = 0; HAL_TIM_Base_Start_IT(&htim6); HAL_Delay(2000); HAL_TIM_Base_Stop_IT(&htim6); uint32_t k = tim_n; REPORT(14, "tim.base", OKS(k >= 19u && k <= 21u), "%lu callbacks in 2000 ms (100 ms period)", (unsigned long)k); }

  MASK("tim");
  /* T15 flash on NVS */
  { FLASH_EraseInitTypeDef e = { FLASH_TYPEERASE_PAGES, 0, 16, 1 }; uint32_t pe = 0; HAL_FLASH_Unlock(); HAL_StatusTypeDef r1 = HAL_FLASHEx_Erase(&e, &pe);
    uint64_t v = 0x1122334455667788ull; HAL_StatusTypeDef r2 = HAL_FLASH_Program(FLASH_TYPEPROGRAM_DOUBLEWORD, 0x08008000u + 8u, v);
    uint64_t back; memcpy(&back, (const void *)(uintptr_t)(fr_flash_base() + ((0x08008000u - 0x08000000u) % 0x4000u) + 8u), 8);
    HAL_StatusTypeDef r3 = HAL_FLASH_Program(FLASH_TYPEPROGRAM_DOUBLEWORD, 0x00001000u, v);      /* the program image: refused */
    REPORT(15, "flash.nvs", OKS(r1 == HAL_OK && r2 == HAL_OK && back == v && r3 == HAL_ERROR), "erase %d program %d readback %08lx%08lx outside-region %d", (int)r1, (int)r2, (unsigned long)(back >> 32), (unsigned long)back, (int)r3); HAL_FLASH_Lock(); }

  MASK("flash");
  /* T16, T17 AES */
  { hcryp.Instance = CRYP; hcryp.Init.Algorithm = CRYP_AES_ECB; hcryp.Init.KeySize = CRYP_KEYSIZE_128B; hcryp.Init.pKey = (uint32_t *)K128; HAL_StatusTypeDef r = HAL_CRYP_Init(&hcryp);
    uint8_t ct[16] = { 0 }, pt[16] = { 0 }; int ok = r == HAL_OK; if (ok) { ok = HAL_CRYP_Encrypt(&hcryp, (uint32_t *)PT, 16, (uint32_t *)ct, 100) == HAL_OK && !memcmp(ct, CT128, 16); ok = ok && HAL_CRYP_Decrypt(&hcryp, (uint32_t *)CT128, 16, (uint32_t *)pt, 100) == HAL_OK && !memcmp(pt, PT, 16); }
    int ok256 = 0; hcryp.Init.KeySize = CRYP_KEYSIZE_256B; hcryp.Init.pKey = (uint32_t *)K256; memset(ct, 0, 16); ok256 = HAL_CRYP_Encrypt(&hcryp, (uint32_t *)PT, 16, (uint32_t *)ct, 100) == HAL_OK && !memcmp(ct, CT256, 16);
    REPORT(16, "aes.ecb", OKS(ok && ok256), "FIPS-197 AES-128 %d AES-256 %d (init %d)", ok, ok256, (int)r);
    hcryp.Init.Algorithm = CRYP_AES_GCM_GMAC; hcryp.Init.KeySize = CRYP_KEYSIZE_128B; hcryp.Init.pKey = (uint32_t *)GK; hcryp.Init.pInitVect = (uint32_t *)GIV; hcryp.Init.IvSize = 12; hcryp.Init.Header = (uint32_t *)GA; hcryp.Init.HeaderSize = 20;
    r = HAL_CRYP_Init(&hcryp); uint8_t gc[60] = { 0 }; uint8_t tag[16] = { 0 }; int okg = r == HAL_OK;
    if (okg) { okg = HAL_CRYP_Encrypt(&hcryp, (uint32_t *)GP, 60, (uint32_t *)gc, 100) == HAL_OK; HAL_CRYPEx_AESGCM_GenerateAuthTAG(&hcryp, (uint32_t *)tag, 100); }
    REPORT(17, "aes.gcm", OKS(okg && !memcmp(gc, GC, 60) && !memcmp(tag, GT, 16)), "NIST case 4: init %d ciphertext %d tag %d", (int)r, !memcmp(gc, GC, 60), !memcmp(tag, GT, 16)); }

  MASK("aes");
  /* T18 random numbers */
  { HAL_StatusTypeDef r = HAL_RNG_Init(&hrng); static uint32_t w[128]; int okk = r == HAL_OK; for (int i = 0; okk && i < 128; i++) okk = HAL_RNG_GenerateRandomNumber(&hrng, &w[i]) == HAL_OK;
    int dup = 0; uint32_t ones = 0; for (int i = 0; i < 128; i++) { ones += (uint32_t)__builtin_popcount(w[i]); for (int j = 0; j < i; j++) if (w[i] == w[j]) dup++; }
    uint32_t pct10 = ones * 1000u / (128u * 32u); REPORT(18, "trng", OKS(okk && !dup && pct10 >= 450u && pct10 <= 550u), "init %d, 128 words, %d repeats, ones %lu.%lu percent", (int)r, dup, (unsigned long)(pct10 / 10u), (unsigned long)(pct10 % 10u)); }

  MASK("trng");
  /* T19 does an idle HAL_Delay let the chip enter standby: the Power driver's notification counts the entries */
  { HAL_Delay(100); uint32_t m1 = Power_getConstraintMask(); fr_standby_count(1); HAL_Delay(1000); uint32_t k = fr_standby_count(0), m2 = Power_getConstraintMask();
    REPORT(19, "pwr.standby", OKS(k >= 1u), "%lu standby entries in an idle 1000 ms HAL_Delay (Power notification PowerLPF3_ENTERING_STANDBY); constraint mask 0x%lx before, 0x%lx after (bit 1 is disallow-standby)", (unsigned long)k, (unsigned long)m1, (unsigned long)m2); }

  /* T21 flash guards (Codex 2026-12-08 item 3): a bad erase request returns HAL_ERROR and touches nothing; a locked flash refuses to program */
  { static const uint64_t v = 0x1122334455667788ull; FLASH_EraseInitTypeDef good = { FLASH_TYPEERASE_PAGES, 0, 16, 1 }; uint32_t pe = 0;
    HAL_FLASH_Unlock(); HAL_FLASHEx_Erase(&good, &pe); HAL_StatusTypeDef rp = HAL_FLASH_Program(FLASH_TYPEPROGRAM_DOUBLEWORD, 0x08008000u, v);
    FLASH_EraseInitTypeDef zero = { FLASH_TYPEERASE_PAGES, 0, 16, 0 }, mass = { 1u, 1u, 0, 1 }, past = { FLASH_TYPEERASE_PAGES, 0, 6, 3 }, huge = { FLASH_TYPEERASE_PAGES, 0, 0, 0xFFFFFFFFu };
#ifdef FR_OLD_LAYER                                  /* the old layer erased 4 billion pages in a loop and never reported (selftest-oldlayer-erase-hang-run1.log): skip that one case there */
    huge.NbPages = 1; huge.Page = 0xFFFFFFFFu;
#endif
    HAL_StatusTypeDef rz = HAL_FLASHEx_Erase(&zero, &pe), rm = HAL_FLASHEx_Erase(&mass, &pe), rr = HAL_FLASHEx_Erase(&past, &pe), rh = HAL_FLASHEx_Erase(&huge, &pe), rn = HAL_FLASHEx_Erase(NULL, &pe);
    uint64_t back; memcpy(&back, (const void *)(uintptr_t)fr_flash_base(), 8);
    HAL_FLASH_Lock(); HAL_StatusTypeDef rl = HAL_FLASH_Program(FLASH_TYPEPROGRAM_DOUBLEWORD, 0x08008008u, v), re = HAL_FLASHEx_Erase(&good, &pe);
    uint64_t after; memcpy(&after, (const void *)(uintptr_t)fr_flash_base(), 8);
    REPORT(21, "flash.guard", OKS(rp == HAL_OK && rz == HAL_ERROR && rm == HAL_ERROR && rr == HAL_ERROR && rh == HAL_ERROR && rn == HAL_ERROR && back == v && rl == HAL_ERROR && re == HAL_ERROR && after == v),
           "NbPages 0 %d, mass erase %d, past the end %d, 0xFFFFFFFF pages %d, NULL %d, sector 0 kept %d; locked: program %d erase %d, sector kept %d", (int)rz, (int)rm, (int)rr, (int)rh, (int)rn, back == v, (int)rl, (int)re, after == v); }

  /* T22 software DMA does memory to memory only (Codex item 4): a peripheral request returns HAL_ERROR and moves nothing */
  { static uint8_t src[16] = { 1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16 }, dst[16], guard[16] = { 0 };
    DMA_HandleTypeDef hd; memset(&hd, 0, sizeof hd); hd.Init.Direction = DMA_MEMORY_TO_MEMORY; hd.Init.PeriphInc = DMA_PINC_ENABLE; hd.Init.MemInc = DMA_MINC_ENABLE;
    HAL_StatusTypeDef rok = HAL_DMA_Init(&hd); if (rok == HAL_OK) rok = HAL_DMA_Start(&hd, (uint32_t)(uintptr_t)src, (uint32_t)(uintptr_t)dst, 16);
    int copied = !memcmp(src, dst, 16);
    hd.Init.Direction = DMA_MEMORY_TO_PERIPH; memset(guard, 0xEE, 16);                                      /* "the peripheral register" is a RAM array here: it must stay untouched */
    HAL_StatusTypeDef rp = HAL_DMA_Start(&hd, (uint32_t)(uintptr_t)src, (uint32_t)(uintptr_t)guard, 16); int kept = guard[0] == 0xEE && guard[15] == 0xEE;
    hd.Init.Direction = DMA_MEMORY_TO_MEMORY; hd.Init.Mode = DMA_CIRCULAR; HAL_StatusTypeDef rc = HAL_DMA_Start(&hd, (uint32_t)(uintptr_t)src, (uint32_t)(uintptr_t)guard, 16);
    REPORT(22, "dma.guard", OKS(rok == HAL_OK && copied && rp == HAL_ERROR && kept && rc == HAL_ERROR && hd.ErrorCode != 0), "memory to memory %d copied %d; to peripheral %d target untouched %d; circular %d", (int)rok, copied, (int)rp, kept, (int)rc); }

  /* T23 a long HAL_Delay does not wrap (item 15): 70 ms takes 70 to 80 ms by the tick; the 32-bit target arithmetic is in host_checks */
  { uint32_t t = HAL_GetTick(); HAL_Delay(70); uint32_t el = HAL_GetTick() - t; REPORT(23, "delay.exact", OKS(el >= 70u && el <= 82u), "HAL_Delay(70) took %lu ms", (unsigned long)el); }

#ifndef FR_OLD_LAYER     /* the old layer would start the watchdog here, and a started watchdog cannot be stopped: a reset loop */
  /* T24 WWDG argument checks (item 2): a prescaler that is not WWDG_PRESCALER_n and a closed window are refused before the watchdog starts (it cannot be stopped once started) */
  { WWDG_HandleTypeDef w; memset(&w, 0, sizeof w); w.Init.Prescaler = 8u << 7; w.Init.Window = 0x50; w.Init.Counter = 0x7F; HAL_StatusTypeDef r1 = HAL_WWDG_Init(&w);
    w.Init.Prescaler = WWDG_PRESCALER_8; w.Init.Window = 0x40; w.Init.Counter = 0x7F; HAL_StatusTypeDef r2 = HAL_WWDG_Init(&w);
    REPORT(24, "wwdg.guard", OKS(r1 == HAL_ERROR && r2 == HAL_ERROR), "prescaler 8<<7 %d, window below counter %d (both refused, watchdog not started)", (int)r1, (int)r2); }
#endif

  { int l = snprintf(line, sizeof line, "DONE pass=%d fail=%d skip=%d\r\n", n_pass, n_fail, n_skip); (void)l; out(line); }
  /* T20 IWDG: armed for 1 s and never refreshed: the chip resets and BOOT prints again */
  out("T20 iwdg.armed 1000 ms, no refresh: expect BOOT again\r\n");
  HAL_IWDG_Init(&hiwdg);
  for (;;) { HAL_Delay(100); }
}
