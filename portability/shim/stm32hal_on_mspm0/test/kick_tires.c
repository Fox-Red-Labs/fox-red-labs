/* Robustness pass ("kick the tires") for the STM32 HAL layer: a few seconds of wrong arguments, boundaries, short repeat loops and interrupts landing inside blocking
 * calls. ST HAL calls only (plus the chip's UART and SPI internal loopbacks, so no wires). Each row is "K<n> <name> PASS|FAIL|SKIP <detail>" and the program ends with a
 * COUNT line, like the self-test. A call that faults is caught by the hard-fault handler below: it records the faulting pc, resumes in a trampoline that jumps back to the row
 * (setjmp), and the row fails with the pc in its detail, so one crash does not hide the rows after it.
 * What each call must return is what ST's HAL returns: HAL_ERROR for a NULL handle in an Init call and for a NULL buffer or zero length in the UART, SPI and I2C memory calls,
 * HAL_TIMEOUT when a timeout of 0 or 1 ms runs out, HAL_OK only when the work was done.
 * Build: BOARD=<board> FR_STACK=1024 build.sh kick_tires <board syscfg> test/kick_tires.c -DUSE_HAL_DRIVER -DFR_SPI_INTERNAL_LOOPBACK  (the stack row needs room to paint) */
#include <stdio.h>
#include <setjmp.h>
#include "ti_msp_dl_config.h"

static UART_HandleTypeDef huart = { .Instance = USART1, .Init = { 115200, UART_WORDLENGTH_8B, UART_STOPBITS_1, UART_PARITY_NONE, UART_MODE_TX_RX, 0, 0 } };
#if FR_HAS_I2C
static I2C_HandleTypeDef hi2c = { .Instance = I2C1, .Init = { 100000, 0, 0, I2C_ADDRESSINGMODE_7BIT } };
#endif
#if FR_HAS_SPI
static SPI_HandleTypeDef hspi = { .Instance = SPI1, .Init = { SPI_MODE_MASTER, 0, 8, 0, 0, 0, SPI_BAUDRATEPRESCALER_16, 0 } };
#endif
static ADC_HandleTypeDef hadc = { .Instance = ADC1 };
static TIM_HandleTypeDef htim6 = { .Instance = TIM6, .Init = { 31, 0, 199, 0, 0, 0 } };     /* 5 kHz at 32 MHz */
static TIM_HandleTypeDef htim1 = { .Instance = TIM1, .Init = { 31, 0, 999, 0, 0, 0 } };

static unsigned n_p, n_f, n_s;
#if defined(FR_UART_TX_PINCM)
#define KICK_TX_OFF() DL_GPIO_initDigitalInput(FR_UART_TX_PINCM)
#define KICK_TX_ON()  DL_GPIO_initPeripheralOutputFunction(FR_UART_TX_PINCM, FR_UART_TX_FUNC)
#elif defined(__MSPM0G5187__)
#define KICK_TX_OFF() DL_GPIO_initDigitalInput(IOMUX_PINCM21)
#define KICK_TX_ON()  DL_GPIO_initPeripheralOutputFunction(IOMUX_PINCM21, IOMUX_PINCM21_PF_UC0_TX)
#else
#define KICK_TX_OFF() DL_GPIO_initDigitalInput(IOMUX_PINCM21)
#define KICK_TX_ON()  DL_GPIO_initPeripheralOutputFunction(IOMUX_PINCM21, IOMUX_PINCM21_PF_UART0_TX)
#endif
static int lb;                                          /* 1 while the UART's internal loopback is on: a console line is sent with it off */
static void lb_set(int on) { if (on) { KICK_TX_OFF(); DL_UART_Main_enableLoopbackMode(FR_DLUART(FR_UART0)); } else { DL_UART_Main_disableLoopbackMode(FR_DLUART(FR_UART0)); KICK_TX_ON(); while (!DL_UART_Main_isRXFIFOEmpty(FR_DLUART(FR_UART0))) (void)DL_UART_Main_receiveData(FR_DLUART(FR_UART0)); } lb = on; }
static void out(const char *s) { int was = lb; if (was) lb_set(0); n_p += strstr(s, " PASS ") != 0; n_f += strstr(s, " FAIL ") != 0; n_s += strstr(s, " SKIP ") != 0; HAL_UART_Transmit(&huart, (const uint8_t *)s, (uint16_t)strlen(s), 1000); if (was) lb_set(1); }
static void count_line(int k, int n) { char b[80]; snprintf(b, sizeof b, "COUNT boot=%d of %d pass=%d fail=%d skip=%d\r\n", k, n, (int)n_p, (int)n_f, (int)n_s); out(b); }
static char line[700];
#define REPORT(n, row, state, ...) do { int l = snprintf(line, sizeof line, "K%d %s %s ", n, row, state); \
  l += snprintf(line + l, sizeof line - l, __VA_ARGS__); snprintf(line + l, sizeof line - l, "\r\n"); out(line); } while (0)
#define PF(ok) ((ok) ? "PASS" : "FAIL")

/* ---- the fault catcher ---- */
static jmp_buf jb; static volatile int in_try, faulted; static volatile uint32_t fault_pc, last_fault_pc;
static void trampoline(void) { longjmp(jb, 1); }
void hf_c(uint32_t *frame) {
  fault_pc = frame[6];
  if (in_try) { frame[6] = (uint32_t)&trampoline & ~1u; return; }
  /* a fault outside a guarded call: say where, then stop */
  static const char hex[] = "0123456789abcdef"; const char *m = "\r\nK0 hardfault FAIL outside a guarded call, pc=0x";
  for (const char *p = m; *p; p++) DL_UART_Main_transmitDataBlocking(FR_DLUART(FR_UART0), (uint8_t)*p);
  for (int i = 28; i >= 0; i -= 4) DL_UART_Main_transmitDataBlocking(FR_DLUART(FR_UART0), (uint8_t)hex[(fault_pc >> i) & 15u]);
  { const char *m2 = " lr=0x"; for (const char *p = m2; *p; p++) DL_UART_Main_transmitDataBlocking(FR_DLUART(FR_UART0), (uint8_t)*p);
    for (int i = 28; i >= 0; i -= 4) DL_UART_Main_transmitDataBlocking(FR_DLUART(FR_UART0), (uint8_t)hex[(frame[5] >> i) & 15u]); }
  DL_UART_Main_transmitDataBlocking(FR_DLUART(FR_UART0), '\r'); DL_UART_Main_transmitDataBlocking(FR_DLUART(FR_UART0), '\n');
  for (;;) { }
}
__attribute__((naked)) void HardFault_Handler(void) { __asm volatile("mrs r0, msp\n ldr r1, =hf_c\n blx r1\n ldr r0, =0xFFFFFFF9\n bx r0\n .ltorg\n"); }
#define GUARD(stmt) do { faulted = 0; if (setjmp(jb) == 0) { in_try = 1; stmt; in_try = 0; } else { in_try = 0; faulted = 1; last_fault_pc = fault_pc; } } while (0)

/* a list of what failed, for the detail of a row */
static char why[200]; static int why_n;
static void fail_add(const char *what, int status, int fl) { why_n += snprintf(why + why_n, sizeof why - why_n, "%s%s %s", why_n ? "; " : "", what, fl ? "FAULT" : "status"); if (!fl) why_n += snprintf(why + why_n, sizeof why - why_n, " %d", status); if (fl) why_n += snprintf(why + why_n, sizeof why - why_n, " pc=0x%x", (unsigned)last_fault_pc); }
static volatile HAL_StatusTypeDef rs;
#define EXPECT(what, call, want) do { rs = (HAL_StatusTypeDef)99; GUARD(rs = (call)); if (faulted || rs != (want)) fail_add(what, (int)rs, faulted); } while (0)
static void why_reset(void) { why_n = 0; why[0] = 0; }

static volatile uint32_t tick5k, cb_rx, cb_tx;
void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *h) { if (h == &htim6) { tick5k++; (void)HAL_GetTick(); } }
void HAL_UART_TxCpltCallback(UART_HandleTypeDef *h) { (void)h; cb_tx++; }
void HAL_UART_RxCpltCallback(UART_HandleTypeDef *h) { (void)h; cb_rx++; }

extern uint32_t __stack, __STACK_END;                      /* the linker's stack bounds */
static uint32_t stack_low_used(void) { uint32_t *p = &__stack; while (p < &__STACK_END && *p == 0xA5A5A5A5u) p++; return (uint32_t)(&__STACK_END - p) * 4u; }   /* bytes used from the top, deepest point so far */
static __attribute__((noinline)) void stack_paint(void) { uint32_t sp; __asm volatile("mov %0, sp" : "=r"(sp)); uint32_t *p = &__stack; while ((uint32_t)p < sp - 64u) *p++ = 0xA5A5A5A5u; }   /* below the live frames only */

int main(void) {
  SYSCFG_DL_init();
  HAL_Init();
#ifdef __MSPM0L2228__
  uint32_t cause = fr_pwr_reset_cause();
#else
  uint32_t cause = (uint32_t)DL_SYSCTL_getResetCause();
#endif
  HAL_UART_Init(&huart);
  snprintf(line, sizeof line, "\r\nBOOT stm32-hal-kick reset_cause=0x%x stack=%u\r\n", (unsigned)cause, (unsigned)((uint32_t)&__STACK_END - (uint32_t)&__stack)); out(line);
  static uint8_t b1[64], b2[64]; uint32_t t0, el;

  /* K1 a NULL handle in an Init call: ST returns HAL_ERROR */
  why_reset();
  EXPECT("UART_Init", HAL_UART_Init(NULL), HAL_ERROR);
#if FR_HAS_SPI
  EXPECT("SPI_Init", HAL_SPI_Init(NULL), HAL_ERROR);
#endif
#if FR_HAS_I2C
  EXPECT("I2C_Init", HAL_I2C_Init(NULL), HAL_ERROR);
#endif
  EXPECT("ADC_Init", HAL_ADC_Init(NULL), HAL_ERROR);
  EXPECT("TIM_Base_Init", HAL_TIM_Base_Init(NULL), HAL_ERROR);
  EXPECT("TIM_PWM_Init", HAL_TIM_PWM_Init(NULL), HAL_ERROR);
  EXPECT("UART_DeInit", HAL_UART_DeInit(NULL), HAL_ERROR);
  REPORT(1, "args.null_handle_init", PF(why_n == 0), "7 Init and DeInit calls with a NULL handle; %s", why_n ? why : "all returned HAL_ERROR");

  /* K2 a NULL buffer or a zero length: ST returns HAL_ERROR (UART, SPI and the I2C memory calls) */
  why_reset();
  EXPECT("UART_Transmit(NULL)", HAL_UART_Transmit(&huart, NULL, 4, 10), HAL_ERROR);
  EXPECT("UART_Transmit(len 0)", HAL_UART_Transmit(&huart, b1, 0, 10), HAL_ERROR);
  EXPECT("UART_Receive(NULL)", HAL_UART_Receive(&huart, NULL, 4, 10), HAL_ERROR);
  EXPECT("UART_Receive(len 0)", HAL_UART_Receive(&huart, b1, 0, 10), HAL_ERROR);
  EXPECT("UART_Transmit_IT(NULL)", HAL_UART_Transmit_IT(&huart, NULL, 4), HAL_ERROR);
  EXPECT("UART_Receive_IT(len 0)", HAL_UART_Receive_IT(&huart, b1, 0), HAL_ERROR);
  EXPECT("UART_Transmit_DMA(NULL)", HAL_UART_Transmit_DMA(&huart, NULL, 4), HAL_ERROR);
  EXPECT("UART_Receive_DMA(len 0)", HAL_UART_Receive_DMA(&huart, b1, 0), HAL_ERROR);
#if FR_HAS_SPI
  HAL_SPI_Init(&hspi);
  EXPECT("SPI_Transmit(NULL)", HAL_SPI_Transmit(&hspi, NULL, 4, 10), HAL_ERROR);
  EXPECT("SPI_Transmit(len 0)", HAL_SPI_Transmit(&hspi, b1, 0, 10), HAL_ERROR);
  EXPECT("SPI_Receive(NULL)", HAL_SPI_Receive(&hspi, NULL, 4, 10), HAL_ERROR);
  EXPECT("SPI_TransmitReceive(NULL)", HAL_SPI_TransmitReceive(&hspi, NULL, b2, 4, 10), HAL_ERROR);
  EXPECT("SPI_TransmitReceive(len 0)", HAL_SPI_TransmitReceive(&hspi, b1, b2, 0, 10), HAL_ERROR);
#endif
#if FR_HAS_I2C
  HAL_I2C_Init(&hi2c);
  EXPECT("I2C_Mem_Write(NULL)", HAL_I2C_Mem_Write(&hi2c, 0x3C << 1, 0, I2C_MEMADD_SIZE_8BIT, NULL, 2, 10), HAL_ERROR);
  EXPECT("I2C_Mem_Read(len 0)", HAL_I2C_Mem_Read(&hi2c, 0x3C << 1, 0, I2C_MEMADD_SIZE_8BIT, b1, 0, 10), HAL_ERROR);
#endif
  REPORT(2, "args.null_buffer_zero_length", PF(why_n == 0 && huart.gState == HAL_UART_STATE_READY), "UART, SPI and I2C memory calls with a NULL buffer or length 0; UART state %d; %s", (int)huart.gState, why_n ? why : "all returned HAL_ERROR");

  /* K3 a wrong call must not leave the call busy: a good call right after still works (UART loopback 4 bytes, SPI loopback 16 bytes) */
  why_reset();
  lb_set(1);
  for (int i = 0; i < 8; i++) { b1[i] = (uint8_t)(0x40 + i); b2[i] = 0; }
  EXPECT("UART_Transmit after errors", HAL_UART_Transmit(&huart, b1, 4, 100), HAL_OK);
  EXPECT("UART_Receive after errors", HAL_UART_Receive(&huart, b2, 4, 100), HAL_OK);
  int uart_data_ok = !memcmp(b1, b2, 4);
#if FR_HAS_SPI
  for (int i = 0; i < 16; i++) { b1[i] = (uint8_t)(0xC0 + i); b2[i] = 0; }
  EXPECT("SPI_TransmitReceive after errors", HAL_SPI_TransmitReceive(&hspi, b1, b2, 16, 100), HAL_OK);
  int spi_data_ok = !memcmp(b1, b2, 16);
#else
  int spi_data_ok = 1;
#endif
  REPORT(3, "args.good_call_after_bad", PF(why_n == 0 && uart_data_ok && spi_data_ok), "UART data equal %d, SPI data equal %d; %s", uart_data_ok, spi_data_ok, why_n ? why : "status HAL_OK both");

  /* K4 length boundaries: 1 byte, and a long SPI transfer (1024 bytes, 16 times the FIFO) */
  why_reset();
  b1[0] = 0x5A; b2[0] = 0; EXPECT("UART 1 byte out", HAL_UART_Transmit(&huart, b1, 1, 100), HAL_OK); EXPECT("UART 1 byte in", HAL_UART_Receive(&huart, b2, 1, 100), HAL_OK);
  int one_ok = b2[0] == 0x5A; int long_ok = 1;
#if FR_HAS_SPI
  { static uint8_t big_t[1024], big_r[1024]; for (int i = 0; i < 1024; i++) { big_t[i] = (uint8_t)(i * 7); big_r[i] = 0; }
    EXPECT("SPI 1024 bytes", HAL_SPI_TransmitReceive(&hspi, big_t, big_r, 1024, 200), HAL_OK); long_ok = !memcmp(big_t, big_r, 1024);
    b1[0] = 0x33; b2[0] = 0; EXPECT("SPI 1 byte", HAL_SPI_TransmitReceive(&hspi, b1, b2, 1, 100), HAL_OK); one_ok = one_ok && b2[0] == 0x33; }
#endif
  REPORT(4, "args.length_one_and_long", PF(why_n == 0 && one_ok && long_ok), "1-byte UART and SPI data ok %d, 1024-byte SPI data ok %d; %s", one_ok, long_ok, why_n ? why : "status HAL_OK");
  out("K4b args.length_past_maximum SKIP the size argument is 16 bits: the largest value is 65535 and one past it cannot be written; sending 65535 bytes at 115200 baud takes 5.7 s\r\n");
  lb_set(0);

  /* K5 flash: the last two pages erase and program; one past the end, a misaligned address and a second program of a written word are refused */
  {
    uint32_t pages = (FR_FLASH_CHIP_END - FR_FLASH_PHYS_BASE) / FLASH_PAGE_SIZE, p1 = pages - 2u, p2 = pages - 1u, pe = 0, a1 = FLASH_BASE + p1 * FLASH_PAGE_SIZE, a2 = FLASH_BASE + p2 * FLASH_PAGE_SIZE;
    why_reset(); HAL_FLASH_Unlock();
    FLASH_EraseInitTypeDef e = { FLASH_TYPEERASE_PAGES, 0, p1, 2 };
    EXPECT("erase last two pages", HAL_FLASHEx_Erase(&e, &pe), HAL_OK);
    int blank = *(volatile uint32_t *)a1 == 0xFFFFFFFFu && *(volatile uint32_t *)(a2 + FLASH_PAGE_SIZE - 4) == 0xFFFFFFFFu;
    EXPECT("program first double word of the first page", HAL_FLASH_Program(FLASH_TYPEPROGRAM_DOUBLEWORD, a1, 0x1111222233334444ull), HAL_OK);
    EXPECT("program last double word of the last page", HAL_FLASH_Program(FLASH_TYPEPROGRAM_DOUBLEWORD, FR_FLASH_CHIP_END - 8u, 0x5555666677778888ull), HAL_OK);
    int rb = *(volatile uint32_t *)a1 == 0x33334444u && *(volatile uint32_t *)(a1 + 4) == 0x11112222u && *(volatile uint32_t *)(FR_FLASH_CHIP_END - 8u) == 0x77778888u;
    EXPECT("program at the end of flash", HAL_FLASH_Program(FLASH_TYPEPROGRAM_DOUBLEWORD, FR_FLASH_CHIP_END, 1ull), HAL_ERROR);
    EXPECT("program misaligned", HAL_FLASH_Program(FLASH_TYPEPROGRAM_DOUBLEWORD, a1 + 12u, 1ull), HAL_ERROR);
    EXPECT("program a written word again", HAL_FLASH_Program(FLASH_TYPEPROGRAM_DOUBLEWORD, a1, 0x0F0F0F0F0F0F0F0Full), HAL_ERROR);
    int unchanged = *(volatile uint32_t *)a1 == 0x33334444u;
    FLASH_EraseInitTypeDef e2 = { FLASH_TYPEERASE_PAGES, 0, pages, 1 }; pe = 0xDEAD;
    EXPECT("erase one page past the end", HAL_FLASHEx_Erase(&e2, &pe), HAL_ERROR);
    FLASH_EraseInitTypeDef e3 = { FLASH_TYPEERASE_PAGES, 0, p2, 2 }; pe = 0xDEAD;
    EXPECT("erase two pages from the last", HAL_FLASHEx_Erase(&e3, &pe), HAL_ERROR);
    EXPECT("erase the scratch pages again", HAL_FLASHEx_Erase(&e, &pe), HAL_OK);
    HAL_FLASH_Lock();
    REPORT(5, "flash.bounds", PF(why_n == 0 && blank && rb && unchanged), "pages %u, scratch %u and %u: blank after erase %d, read back %d, a refused program left the word unchanged %d; %s", (unsigned)pages, (unsigned)p1, (unsigned)p2, blank, rb, unchanged, why_n ? why : "refusals returned HAL_ERROR");
  }

  /* K6 timeouts: 0 ms and 1 ms with nothing to receive come back HAL_TIMEOUT within a tick or two; with data waiting a timeout of 0 still returns it; HAL_MAX_DELAY returns when the work is done */
  {
    why_reset(); uint32_t worst = 0;
    static const uint32_t tos[] = { 0, 1, 2, 5 };
    for (unsigned i = 0; i < 4; i++) { t0 = HAL_GetTick(); EXPECT("UART_Receive timeout", HAL_UART_Receive(&huart, b2, 1, tos[i]), HAL_TIMEOUT); el = HAL_GetTick() - t0; if (el > worst) worst = el; if (el > tos[i] + 2u) fail_add("UART_Receive returned late", (int)el, 0); }
    lb_set(1); b1[0] = 0x77; b2[0] = 0;
    HAL_UART_Transmit(&huart, b1, 1, 100); HAL_Delay(2);
    EXPECT("UART_Receive timeout 0 with data waiting", HAL_UART_Receive(&huart, b2, 1, 0), HAL_OK); int got = b2[0] == 0x77;
    t0 = HAL_GetTick(); EXPECT("UART_Transmit HAL_MAX_DELAY", HAL_UART_Transmit(&huart, b1, 1, HAL_MAX_DELAY), HAL_OK); EXPECT("UART_Receive HAL_MAX_DELAY", HAL_UART_Receive(&huart, b2, 1, HAL_MAX_DELAY), HAL_OK); el = HAL_GetTick() - t0;
    lb_set(0);
#if FR_HAS_I2C
    /* an empty bus must answer with the no-acknowledge error (HAL_ERROR) at once. If the bus gives no acknowledge signal at all (the LP-MSPM0L2228's I2C pads: the call runs out its
       timeout, HAL_TIMEOUT), the call without a time limit would never return, so that sub-case is skipped and said so. */
    t0 = HAL_GetTick(); GUARD(rs = HAL_I2C_Master_Transmit(&hi2c, 0x3C << 1, b1, 1, 20)); uint32_t ie = HAL_GetTick() - t0; if (faulted || ie > 60u) fail_add("I2C empty bus, 20 ms", (int)rs, faulted);
    if (rs == HAL_ERROR) { t0 = HAL_GetTick(); EXPECT("I2C empty bus, HAL_MAX_DELAY", HAL_I2C_Master_Transmit(&hi2c, 0x3C << 1, b1, 1, HAL_MAX_DELAY), HAL_ERROR); ie = HAL_GetTick() - t0; if (ie > 100u) fail_add("I2C HAL_MAX_DELAY did not return at the no-acknowledge", (int)ie, 0); EXPECT("I2C empty bus, timeout 0", HAL_I2C_Master_Transmit(&hi2c, 0x3C << 1, b1, 1, 0), HAL_ERROR); }
    else out("K6b i2c.empty_bus_max_delay SKIP this board's I2C pads give no no-acknowledge on an empty bus (the call returns HAL_TIMEOUT after its timeout), so a call with no time limit would not return\r\n");
#endif
#if FR_HAS_SPI
    { static uint8_t st[200], sr[200]; HAL_StatusTypeDef r = HAL_ERROR; GUARD(r = HAL_SPI_TransmitReceive(&hspi, st, sr, 200, 0)); if (faulted || (r != HAL_OK && r != HAL_TIMEOUT)) fail_add("SPI 200 bytes, timeout 0", (int)r, faulted); }
#endif
    REPORT(6, "time.timeouts_zero_one_max", PF(why_n == 0 && got && el < 50u), "UART_Receive with nothing waiting at 0, 1, 2 and 5 ms: slowest %u ms; data waiting and timeout 0 got it %d; HAL_MAX_DELAY pair took %u ms; %s", (unsigned)worst, got, (unsigned)el, why_n ? why : "all as ST");
  }

  /* K7 HAL_Delay(0), the tick wrap and a timeout across it */
  {
    why_reset(); t0 = HAL_GetTick(); HAL_Delay(0); el = HAL_GetTick() - t0; int d0 = el <= 1u;
    t0 = HAL_GetTick(); HAL_Delay(1); uint32_t d1 = HAL_GetTick() - t0;
    uint32_t keep = uwTick; __disable_irq(); uwTick = 0xFFFFFFF0u; __enable_irq();
    t0 = HAL_GetTick(); HAL_Delay(40); uint32_t dw = HAL_GetTick() - t0; int wrapped = HAL_GetTick() < 0x1000u;
    __disable_irq(); uwTick = 0xFFFFFFFCu; __enable_irq();
    t0 = HAL_GetTick(); EXPECT("UART_Receive timeout 6 across the wrap", HAL_UART_Receive(&huart, b2, 1, 6), HAL_TIMEOUT); uint32_t wt = HAL_GetTick() - t0;
    __disable_irq(); uwTick = keep + 100u; __enable_irq();
    REPORT(7, "time.delay_zero_and_tick_wrap", PF(why_n == 0 && d0 && d1 >= 1 && d1 <= 2 && dw >= 40 && dw <= 42 && wrapped && wt >= 5 && wt <= 8),
           "HAL_Delay(0) took %u ms, HAL_Delay(1) %u ms; HAL_Delay(40) across 0xFFFFFFF0 to 0 took %u ms (tick wrapped %d); a 6 ms receive timeout across the wrap took %u ms; %s", (unsigned)el, (unsigned)d1, (unsigned)dw, wrapped, (unsigned)wt, why_n ? why : "ok");
  }

  /* K8 repeat loops: 200 Init, start, stop, DeInit per peripheral. Every call returns HAL_OK (or the no-acknowledge error for I2C), no handle stays busy or locked, and the stack's deepest point after 200 rounds is where it was after 10. */
  {
    why_reset(); stack_paint(); uint32_t k8t0 = HAL_GetTick(), hwm10 = 0; uint32_t bad_calls = 0, call_mask = 0; int busy = 0;
    lb_set(1);
    for (int i = 0; i < 200; i++) {
      HAL_StatusTypeDef r = HAL_OK; int c = 0;
#define C(call) do { if ((call) != HAL_OK) { r = HAL_ERROR; call_mask |= 1u << c; } c++; } while (0)
      C(HAL_UART_Init(&huart)); lb_set(1); C(HAL_UART_Receive_IT(&huart, b2, 1)); C(HAL_UART_Abort(&huart)); C(HAL_UART_Transmit(&huart, b1, 1, 50)); C(HAL_UART_Receive(&huart, b2, 1, 50));
#if FR_HAS_SPI
      C(HAL_SPI_Init(&hspi)); C(HAL_SPI_TransmitReceive(&hspi, b1, b2, 4, 50)); C(HAL_SPI_DeInit(&hspi));
#else
      c += 3;
#endif
#if FR_HAS_I2C
      C(HAL_I2C_Init(&hi2c)); (void)HAL_I2C_Master_Transmit(&hi2c, 0x3C << 1, b1, 1, 50); C(HAL_I2C_DeInit(&hi2c));
#else
      c += 2;
#endif
      { ADC_ChannelConfTypeDef cc = { ADC_CHANNEL_TEMPSENSOR, 1, ADC_SAMPLETIME_DEFAULT }; C(HAL_ADC_Init(&hadc)); C(HAL_ADC_ConfigChannel(&hadc, &cc)); C(HAL_ADC_Start(&hadc)); C(HAL_ADC_PollForConversion(&hadc, 20)); (void)HAL_ADC_GetValue(&hadc); C(HAL_ADC_Stop(&hadc)); C(HAL_ADC_DeInit(&hadc)); }
      C(HAL_TIM_Base_Init(&htim6)); C(HAL_TIM_Base_Start_IT(&htim6)); C(HAL_TIM_Base_Stop_IT(&htim6)); C(HAL_TIM_Base_DeInit(&htim6));
      { TIM_OC_InitTypeDef oc = { TIM_OCMODE_PWM1, 250, TIM_OCPOLARITY_HIGH, TIM_OCNPOLARITY_HIGH, TIM_OCFAST_DISABLE, 0, 0 };
        C(HAL_TIM_PWM_Init(&htim1)); C(HAL_TIM_PWM_ConfigChannel(&htim1, &oc, TIM_CHANNEL_1)); C(HAL_TIM_PWM_Start(&htim1, TIM_CHANNEL_1)); C(HAL_TIM_PWM_Stop(&htim1, TIM_CHANNEL_1)); C(HAL_TIM_PWM_DeInit(&htim1)); }
      if (r != HAL_OK) bad_calls++;
      if (i == 9) hwm10 = stack_low_used();
    }
    uint32_t hwm200 = stack_low_used();
    lb_set(0);
    HAL_UART_Init(&huart);
#if FR_HAS_SPI
    HAL_SPI_Init(&hspi); HAL_SPI_TransmitReceive(&hspi, b1, b2, 4, 50);    /* the state after a last good use: READY, not BUSY */
#endif
#if FR_HAS_I2C
    HAL_I2C_Init(&hi2c); (void)HAL_I2C_Master_Transmit(&hi2c, 0x3C << 1, b1, 1, 50);
#endif
    if (huart.gState != HAL_UART_STATE_READY || huart.RxState != HAL_UART_STATE_READY || huart.Lock != HAL_UNLOCKED) busy |= 1;
#if FR_HAS_SPI
    if (hspi.State != HAL_SPI_STATE_READY) busy |= 2;
#endif
#if FR_HAS_I2C
    if (hi2c.State != HAL_I2C_STATE_READY) busy |= 4;
#endif
    if (hadc.Lock != HAL_UNLOCKED) busy |= 8;
    if (htim6.Lock != HAL_UNLOCKED || htim1.Lock != HAL_UNLOCKED) busy |= 16;
    REPORT(8, "repeat.init_start_stop_deinit_x200", PF(bad_calls == 0 && !busy && hwm200 <= hwm10 + 64u), "200 rounds over UART, SPI, I2C, ADC, timer base and PWM in %u ms: %u rounds with a call not HAL_OK, mask of the calls (bit 0 UART Init, 1 Receive_IT, 2 Abort, 3 Transmit, 4 Receive, 5-7 SPI Init, TransmitReceive, DeInit, 8-9 I2C Init, DeInit, 10-15 ADC Init, Config, Start, Poll, Stop, DeInit, 16-19 Base Init, Start_IT, Stop_IT, DeInit, 20-24 PWM Init, Config, Start, Stop, DeInit) 0x%x; busy or locked mask 0x%x; stack deepest point %u bytes after 10 rounds and %u after 200 (of %u; allowed to differ by one interrupt frame, 64)", (unsigned)(HAL_GetTick() - k8t0), (unsigned)bad_calls, (unsigned)call_mask, busy, (unsigned)hwm10, (unsigned)hwm200, (unsigned)((uint32_t)&__STACK_END - (uint32_t)&__stack));
  }

  /* K9 a 5 kHz timer interrupt lands inside blocking UART and SPI calls: data intact, calls return HAL_OK, the interrupts kept coming */
  {
    why_reset(); htim6.Init.Prescaler = 31; HAL_TIM_Base_Init(&htim6); tick5k = 0; HAL_TIM_Base_Start_IT(&htim6);
    lb_set(1); uint32_t bad = 0; t0 = HAL_GetTick();
    for (int i = 0; i < 150; i++) {
      for (int k = 0; k < 4; k++) { b1[k] = (uint8_t)(i * 3 + k); b2[k] = 0; }
      if (HAL_UART_Transmit(&huart, b1, 4, 100) != HAL_OK || HAL_UART_Receive(&huart, b2, 4, 100) != HAL_OK || memcmp(b1, b2, 4)) bad++;
#if FR_HAS_SPI
      { static uint8_t st[200], sr[200]; for (int k = 0; k < 200; k++) { st[k] = (uint8_t)(i + k); sr[k] = 0; }
        if (HAL_SPI_TransmitReceive(&hspi, st, sr, 200, 100) != HAL_OK || memcmp(st, sr, 200)) bad++; }
#endif
    }
    el = HAL_GetTick() - t0; HAL_TIM_Base_Stop_IT(&htim6); lb_set(0);
    uint32_t exp = el * 5u;
    REPORT(9, "irq.timer_inside_blocking_calls", PF(bad == 0 && tick5k + exp / 10u >= exp && tick5k <= exp + exp / 10u + 2u), "150 UART and SPI rounds in %u ms with a 5 kHz interrupt: %u interrupts (expect about %u), %u rounds with a wrong status or data", (unsigned)el, (unsigned)tick5k, (unsigned)exp, (unsigned)bad);
  }

  out("K10 stack.overflow SKIP not provoked: an overflow would damage the program that reports it; the stack row K8 holds the deepest point instead\r\n");
  out("K11 dma.error_injection SKIP the chip's DMA has no safe way to raise a bus error from software\r\n");
  count_line(1, 1);
  out("DONE\r\n");
  for (;;) { }
}
