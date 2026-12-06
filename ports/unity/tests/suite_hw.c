/* Suite 2: tests that run on the chip and test the chip. No wire, button or other part is needed.
 *
 *   GPIO         PA22 (the LED pin) is written high and low and read back through the input stage
 *   timer        the cycle counter advances once per CPU cycle, never goes backwards across its wrap, and a timer
 *                interrupt arrives on schedule
 *   oscillators  the 24 MHz SYSOSC against the 32.768 kHz LFOSC, two ways: the frequency clock counter, and cycles
 *                counted between two edges of a timer clocked from LFCLK. The limit is the sum of the two data
 *                sheet tolerances (SYSOSC +-2.5 percent, LFOSC +-3 percent, SLASF90E 7.9.1 and 7.9.2).
 *   flash        a 256-byte table in flash against its known CRC-32; the hardware CRC-16 peripheral against a
 *                software CRC-16 over the first 2 kB of flash, and against the standard test string
 *   chip         the factory region reports 16 kB of main flash and 1 kB of SRAM
 *   RAM          a walking-ones pattern through a buffer
 *   stack        after every other test has run, the stack has not come near its end
 * Everything is printed by Unity; the numbers behind the checks also go out as "#FRL" lines for the log.
 */
#include <stdint.h>
#include "unity.h"
#include "ti_msp_dl_config.h"
#include "board.h"

#define SYSOSC_HZ 24000000u
#define LFOSC_HZ  32768u

void setUp(void) {}
void tearDown(void) {}

/* ---------- GPIO ---------- */
void test_gpio_pa22_written_and_read_back(void)
{
    for (int i = 0; i < 16; i++) {
        board_led(i & 1);
        TEST_ASSERT_EQUAL_INT_MESSAGE(i & 1, board_led_read(), "PA22 did not follow the data register");
    }
    DL_GPIO_togglePins(GPIO_LED_PORT, GPIO_LED_PIN_PIN);
    TEST_ASSERT_EQUAL_INT_MESSAGE(0, board_led_read(), "toggle did not flip PA22 (it was high after the loop)");
    board_led(0);
    TEST_ASSERT_EQUAL_INT(0, board_led_read());
}

/* ---------- timers ---------- */
void test_timer_counts_one_per_cpu_cycle(void)
{
    uint32_t t0 = board_cycles();
    delay_cycles(30000);
    uint32_t dt = board_cycles() - t0;
    board_note("delay_30000_counts", dt);
    TEST_ASSERT_UINT32_WITHIN(150, 30000, dt);   /* the timer interrupt can add about 80 cycles inside this window */
}

void test_timer_never_goes_backwards_across_wraps(void)
{
    uint32_t prev = board_cycles(), start = prev;
    for (uint32_t i = 0; i < 20000; i++) {
        uint32_t now = board_cycles();
        TEST_ASSERT_TRUE_MESSAGE((int32_t) (now - prev) >= 0, "cycle counter went backwards");
        prev = now;
    }
    board_note("monotonic_span_cycles", prev - start);
    TEST_ASSERT_TRUE_MESSAGE(prev - start > 65536u * 4u, "run too short to cross four wraps of the 16-bit counter");
}

static volatile uint32_t tick_count;
void TIMA0_IRQHandler(void)
{
    if (DL_Timer_getPendingInterrupt(TIMA0) == DL_TIMER_IIDX_ZERO) tick_count++;
}

void test_timer_interrupt_arrives_every_millisecond(void)
{
    DL_Timer_ClockConfig ccfg = {.clockSel = DL_TIMER_CLOCK_BUSCLK, .divideRatio = DL_TIMER_CLOCK_DIVIDE_1, .prescale = 0};
    DL_Timer_TimerConfig tcfg = {.period = SYSOSC_HZ / 1000u - 1u, .timerMode = DL_TIMER_TIMER_MODE_PERIODIC, .startTimer = DL_TIMER_STOP};
    DL_Timer_reset(TIMA0);
    DL_Timer_enablePower(TIMA0);
    delay_cycles(32);
    DL_Timer_setClockConfig(TIMA0, &ccfg);
    DL_Timer_initTimerMode(TIMA0, &tcfg);
    DL_Timer_enableInterrupt(TIMA0, DL_TIMER_INTERRUPT_ZERO_EVENT);
    tick_count = 0;
    NVIC_EnableIRQ(TIMA0_INT_IRQn);
    DL_Timer_startCounter(TIMA0);
    uint32_t guard = board_cycles();
    while (tick_count < 1 && board_cycles() - guard < 240000u) {}
    uint32_t t1 = board_cycles();
    while (tick_count < 11 && board_cycles() - guard < 24000000u) {}
    uint32_t span = board_cycles() - t1;
    NVIC_DisableIRQ(TIMA0_INT_IRQn);
    DL_Timer_stopCounter(TIMA0);
    board_note("ten_ticks_cycles", span);
    TEST_ASSERT_TRUE_MESSAGE(tick_count >= 11, "fewer than eleven interrupts in a second");
    TEST_ASSERT_UINT32_WITHIN(2000, 240000, span);
}

/* ---------- oscillators ---------- */
void test_sysosc_against_lfosc_by_frequency_clock_counter(void)
{
    DL_SYSCTL_configFCC(DL_SYSCTL_FCC_TRIG_TYPE_RISE_RISE, DL_SYSCTL_FCC_TRIG_SOURCE_LFCLK, DL_SYSCTL_FCC_CLOCK_SOURCE_SYSOSC);
    DL_SYSCTL_setFCCPeriods(DL_SYSCTL_FCC_TRIG_CNT_32);
    DL_SYSCTL_startFCC();
    uint32_t t0 = board_cycles();
    while (!DL_SYSCTL_isFCCDone() && board_cycles() - t0 < 2400000u) {}
    TEST_ASSERT_TRUE_MESSAGE(DL_SYSCTL_isFCCDone(), "frequency clock counter did not finish in 100 ms");
    uint32_t n = DL_SYSCTL_readFCC();
    board_note("fcc_sysosc_counts_per_32_lfclk", n);
    /* 32 LFCLK periods hold 23,437.5 SYSOSC cycles; the limit is 5.5 percent either way */
    TEST_ASSERT_UINT32_WITHIN(1290, 23437, n);
}

void test_sysosc_against_lfosc_by_timer_edges(void)
{
    DL_TimerG_ClockConfig ccfg = {.clockSel = DL_TIMER_CLOCK_LFCLK, .divideRatio = DL_TIMER_CLOCK_DIVIDE_1, .prescale = 0};
    DL_TimerG_TimerConfig tcfg = {.period = 0xFFFF, .timerMode = DL_TIMER_TIMER_MODE_PERIODIC_UP, .startTimer = DL_TIMER_STOP};
    DL_TimerG_reset(TIMG14);
    DL_TimerG_enablePower(TIMG14);
    delay_cycles(32);
    DL_TimerG_setClockConfig(TIMG14, &ccfg);
    DL_TimerG_initTimerMode(TIMG14, &tcfg);
    DL_TimerG_startCounter(TIMG14);
    uint32_t g = board_cycles();
    uint32_t v0 = TIMG14->COUNTERREGS.CTR & 0xFFFFu;
    while ((TIMG14->COUNTERREGS.CTR & 0xFFFFu) == v0 && board_cycles() - g < 240000u) {}   /* first LFCLK edge */
    v0 = TIMG14->COUNTERREGS.CTR & 0xFFFFu;
    uint32_t c0 = board_cycles();
    while (((TIMG14->COUNTERREGS.CTR - v0) & 0xFFFFu) < 1000u && board_cycles() - c0 < 2400000u) {}
    uint32_t cyc = board_cycles() - c0;
    DL_TimerG_stopCounter(TIMG14);
    board_note("cycles_per_1000_lfclk", cyc);
    /* 1000 LFCLK periods hold 732,421 SYSOSC cycles; the limit is 5.5 percent either way, plus 1 LFCLK tick of edge error */
    TEST_ASSERT_UINT32_WITHIN(40300 + 732, 732421, cyc);
}

/* ---------- flash ---------- */
static const uint8_t ramp[256] = {
    0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31,
    32,33,34,35,36,37,38,39,40,41,42,43,44,45,46,47,48,49,50,51,52,53,54,55,56,57,58,59,60,61,62,63,
    64,65,66,67,68,69,70,71,72,73,74,75,76,77,78,79,80,81,82,83,84,85,86,87,88,89,90,91,92,93,94,95,
    96,97,98,99,100,101,102,103,104,105,106,107,108,109,110,111,112,113,114,115,116,117,118,119,120,121,122,123,124,125,126,127,
    128,129,130,131,132,133,134,135,136,137,138,139,140,141,142,143,144,145,146,147,148,149,150,151,152,153,154,155,156,157,158,159,
    160,161,162,163,164,165,166,167,168,169,170,171,172,173,174,175,176,177,178,179,180,181,182,183,184,185,186,187,188,189,190,191,
    192,193,194,195,196,197,198,199,200,201,202,203,204,205,206,207,208,209,210,211,212,213,214,215,216,217,218,219,220,221,222,223,
    224,225,226,227,228,229,230,231,232,233,234,235,236,237,238,239,240,241,242,243,244,245,246,247,248,249,250,251,252,253,254,255};

static uint32_t crc32_sw(const uint8_t *p, uint32_t n)
{
    uint32_t c = 0xFFFFFFFFu;
    while (n--) { c ^= *p++; for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u))); }
    return ~c;
}
static uint16_t crc16_sw(const uint8_t *p, uint32_t n)       /* CRC-16/CCITT-FALSE: polynomial 0x1021, start 0xFFFF, no reflection */
{
    uint16_t c = 0xFFFFu;
    while (n--) { c ^= (uint16_t) (*p++ << 8); for (int k = 0; k < 8; k++) c = (c & 0x8000u) ? (uint16_t) ((c << 1) ^ 0x1021u) : (uint16_t) (c << 1); }
    return c;
}
static uint16_t crc16_hw(const uint8_t *p, uint32_t n)
{
    DL_CRC_enablePower(CRC);
    delay_cycles(32);
    DL_CRC_init(CRC, DL_CRC_16_POLYNOMIAL, DL_CRC_BIT_NOT_REVERSED, DL_CRC_INPUT_ENDIANESS_LITTLE_ENDIAN, DL_CRC_OUTPUT_BYTESWAP_DISABLED);
    DL_CRC_setSeed16(CRC, 0xFFFFu);
    while (n--) DL_CRC_feedData8(CRC, *p++);
    return DL_CRC_getResult16(CRC);
}

void test_flash_table_matches_its_crc32(void)
{
    TEST_ASSERT_EQUAL_HEX32(0x29058C73u, crc32_sw(ramp, sizeof ramp));
}

void test_hardware_crc16_matches_standard_check_value(void)
{
    TEST_ASSERT_EQUAL_HEX16(0x29B1, crc16_sw((const uint8_t *) "123456789", 9));
    TEST_ASSERT_EQUAL_HEX16(0x29B1, crc16_hw((const uint8_t *) "123456789", 9));
}

void test_hardware_crc16_matches_software_over_first_2kb_of_flash(void)
{
    const uint8_t *flash = (const uint8_t *) 0x00000000;
    uint16_t sw = crc16_sw(flash, 2048), hw = crc16_hw(flash, 2048);
    board_note("flash_2kb_crc16", sw);
    TEST_ASSERT_EQUAL_HEX16(sw, hw);
}

/* ---------- chip and RAM ---------- */
void test_factory_region_reports_16kb_flash_and_1kb_sram(void)
{
    board_note("factory_main_flash_kb", DL_FactoryRegion_getMAINFlashSize());
    board_note("factory_sram_kb", DL_FactoryRegion_getSRAMFlashSize());
    board_note("factory_part_number", DL_FactoryRegion_getPartNumber());
    TEST_ASSERT_EQUAL_UINT16(16, DL_FactoryRegion_getMAINFlashSize());
    TEST_ASSERT_EQUAL_UINT16(1, DL_FactoryRegion_getSRAMFlashSize());
}

void test_ram_walking_ones(void)
{
    volatile uint32_t buf[16];
    for (int bit = 0; bit < 32; bit++)
        for (int i = 0; i < 16; i++) {
            buf[i] = 1u << ((bit + i) & 31);
            TEST_ASSERT_EQUAL_HEX32(1u << ((bit + i) & 31), buf[i]);
        }
}

/* ---------- last: the stack ---------- */
void test_zz_stack_never_came_near_its_end(void)
{
    uint32_t peak = board_stack_peak(), size = board_stack_size();
    board_note("stack_peak_in_suite", peak);
    TEST_ASSERT_TRUE_MESSAGE(peak + 128 <= size, "stack used all but 128 bytes of its space");
}
