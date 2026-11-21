/*
 * Board layer for Lua on the LP-MSPM33C321A: 160 MHz SYSPLL clock (TI's sysctl_mclk_syspll setup), the back-channel UART
 * (UC12, PA10 TX, PA11 RX, 115200) with a receive ring filled by the interrupt, SysTick at 1 kHz, the DWT cycle counter,
 * and the RGB LED (red PC26, green PC27, blue PA2). Nothing else on the board or any BoosterPack is touched.
 */
#include <stdint.h>
#include <stddef.h>
#include "ti_msp_dl_config.h"
#include "board.h"

#define RXN 1024
static volatile uint8_t rxbuf[RXN];
static volatile uint16_t rxh, rxt;
static volatile uint32_t tick_ms;
const uint32_t board_cpu_hz = CPUCLK_FREQ;

static GPIO_Regs *const led_port[3] = { GPIO_LEDS_LED_RED_PORT, GPIO_LEDS_LED_GREEN_PORT, GPIO_LEDS_LED_BLUE_PORT };
static const uint32_t led_pin[3] = { GPIO_LEDS_LED_RED_PIN, GPIO_LEDS_LED_GREEN_PIN, GPIO_LEDS_LED_BLUE_PIN };
static const uint32_t led_mux[3] = { GPIO_LEDS_LED_RED_IOMUX, GPIO_LEDS_LED_GREEN_IOMUX, GPIO_LEDS_LED_BLUE_IOMUX };

void SysTick_Handler(void) { tick_ms++; }
static void rx_drain(void)
{
    while (!DL_UART_isRXFIFOEmpty(UART_0_INST)) {
        uint8_t b = DL_UART_receiveData(UART_0_INST);
        uint16_t n = (uint16_t)((rxh + 1) % RXN);
        if (n != rxt) { rxbuf[rxh] = b; rxh = n; }
    }
}
void UART_0_INST_IRQHandler(void)
{
    rx_drain();
    DL_UART_clearInterruptStatus(UART_0_INST, DL_UART_INTERRUPT_RX | DL_UART_INTERRUPT_RX_TIMEOUT_ERROR);
}

uint32_t board_ms(void) { return tick_ms; }
uint32_t board_cycles(void) { return DWT->CYCCNT; }
void board_putc(int c)
{
    while (DL_UART_isTXFIFOFull(UART_0_INST)) {}
    DL_UART_transmitData(UART_0_INST, (uint8_t)c);
}
int board_getc(void)
{
    if (rxt == rxh) {
        /* The interrupt fires at half full (8 bytes) and its timeout flavour did not fire here, so a lone byte (the Enter key)
           sat in the FIFO. Look at the FIFO ourselves, with the interrupt held off so only one side reads it. */
        NVIC_DisableIRQ(UART_0_INST_INT_IRQN); rx_drain(); NVIC_EnableIRQ(UART_0_INST_INT_IRQN);
        if (rxt == rxh) return -1;
    }
    uint8_t b = rxbuf[rxt];
    rxt = (uint16_t)((rxt + 1) % RXN);
    return b;
}
void board_led(int i, int on)
{
    if (i < 0 || i > 2) return;
    if (on) DL_GPIO_setPins(led_port[i], led_pin[i]); else DL_GPIO_clearPins(led_port[i], led_pin[i]);
}
int board_led_get(int i) { return (i >= 0 && i <= 2) ? (DL_GPIO_readPins(led_port[i], led_pin[i]) ? 1 : 0) : 0; }

void board_init(void)
{
    SYSCFG_DL_init();
#ifdef FRL_NOCACHE
    DL_CORE_disableDataCache(); DL_CORE_disableCodeCache();   /* measurement variant: flash reads at 2 wait states with no cache */
#endif
    for (int i = 0; i < 3; i++) {
        /* input stage on, so a pin set as output reads back its level */
        DL_GPIO_initDigitalInputFeatures(led_mux[i], DL_GPIO_INVERSION_DISABLE, DL_GPIO_RESISTOR_NONE, DL_GPIO_HYSTERESIS_DISABLE, DL_GPIO_WAKEUP_DISABLE);
        DL_GPIO_clearPins(led_port[i], led_pin[i]);
        DL_GPIO_enableOutput(led_port[i], led_pin[i]);
    }
    NVIC_EnableIRQ(UART_0_INST_INT_IRQN);
    SysTick->CTRL = 0;
    SysTick->LOAD = CPUCLK_FREQ / 1000 - 1;
    SysTick->VAL = 0;
    SysTick->CTRL = SysTick_CTRL_CLKSOURCE_Msk | SysTick_CTRL_TICKINT_Msk | SysTick_CTRL_ENABLE_Msk;
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CYCCNT = 0;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
}

void board_reset(void) { __DSB(); SCB->AIRCR = (0x5FAu << SCB_AIRCR_VECTKEY_Pos) | SCB_AIRCR_SYSRESETREQ_Msk; for (;;) {} }
