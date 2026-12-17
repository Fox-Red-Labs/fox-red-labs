// LCD set-up matrix for the LP-MSPM0L2228: for each (mux, divider, bias) set, program the LCD module, read the registers back,
// and count LCD frame-start flags for 2 s against SysTick. Prints one line per set. Reads and counts only: no pin outside the LCD module is driven.
#include <stdint.h>
#include <ti/devices/msp/msp.h>
#include <ti/driverlib/driverlib.h>
#include "ti_msp_dl_config.h"

static volatile uint32_t tick_ms;
void SysTick_Handler(void) { tick_ms++; }
static void pc(int c) { DL_UART_Main_transmitDataBlocking(UART_0_INST, (uint8_t)c); }
static void ps(const char *s) { while (*s) { if (*s == '\n') pc('\r'); pc(*s++); } }
static void pd(uint32_t u) { char b[11]; int n = 0; do { b[n++] = '0' + u % 10; u /= 10; } while (u); while (n) pc(b[--n]); }
static void px(uint32_t v) { for (int i = 28; i >= 0; i -= 4) pc("0123456789abcdef"[(v >> i) & 15]); }

typedef struct { const char *name; DL_LCD_MUX_RATE mux; DL_LCD_FREQ_DIVIDE div; int bias4; int pump; } cfg_t;
static const cfg_t cfgs[] = {
    {"static", DL_LCD_MUX_RATE_STATIC, DL_LCD_FREQ_DIVIDE_4, 0, 0},
    {"mux2",   DL_LCD_MUX_RATE_2,      DL_LCD_FREQ_DIVIDE_4, 0, 0},
    {"mux3",   DL_LCD_MUX_RATE_3,      DL_LCD_FREQ_DIVIDE_4, 0, 0},
    {"mux4",   DL_LCD_MUX_RATE_4,      DL_LCD_FREQ_DIVIDE_1, 0, 0},
    {"mux4",   DL_LCD_MUX_RATE_4,      DL_LCD_FREQ_DIVIDE_2, 0, 0},
    {"mux4",   DL_LCD_MUX_RATE_4,      DL_LCD_FREQ_DIVIDE_4, 0, 0},
    {"mux4",   DL_LCD_MUX_RATE_4,      DL_LCD_FREQ_DIVIDE_8, 0, 0},
    {"mux4",   DL_LCD_MUX_RATE_4,      DL_LCD_FREQ_DIVIDE_16, 0, 0},
    {"mux4-b4", DL_LCD_MUX_RATE_4,     DL_LCD_FREQ_DIVIDE_4, 1, 0},
    {"mux4-pump", DL_LCD_MUX_RATE_4,   DL_LCD_FREQ_DIVIDE_4, 0, 1},
    {"mux4-pump-b4", DL_LCD_MUX_RATE_4, DL_LCD_FREQ_DIVIDE_4, 1, 1},
};

int main(void) {
    SYSCFG_DL_init();
    SysTick->LOAD = 32000 - 1; SysTick->VAL = 0;
    SysTick->CTRL = SysTick_CTRL_CLKSOURCE_Msk | SysTick_CTRL_TICKINT_Msk | SysTick_CTRL_ENABLE_Msk;
    ps("\nLCD-SETUP MSPM0L2228 start\n");
    for (unsigned i = 0; i < sizeof cfgs / sizeof cfgs[0]; i++) {
        const cfg_t *c = &cfgs[i];
        DL_LCD_disable(LCD);
        DL_LCD_setMuxRate(LCD, c->mux);
        DL_LCD_setFreqDiv(LCD, c->div);
        DL_LCD_setBias(LCD, c->bias4 ? DL_LCD_BIAS_ONE_FOURTH : DL_LCD_BIAS_ONE_THIRD);
        if (c->pump) {   // internal reference and charge pump: bias from the chip, not from AVDD
            DL_LCD_setBiasVoltageSource(LCD, DL_LCD_BIAS_VOLTAGE_SOURCE_R33);
            DL_LCD_setR33source(LCD, DL_LCD_R33_SOURCE_INTERNAL);
            DL_LCD_setVREFInternal(LCD, DL_LCD_VREF_INTERNAL_3_02V);
            DL_LCD_enableVREFInternal(LCD); DL_LCD_enableChargePump(LCD); DL_LCD_enableInternalBias(LCD);
        } else {
            DL_LCD_disableChargePump(LCD); DL_LCD_disableVREFInternal(LCD);
            DL_LCD_setBiasVoltageSource(LCD, DL_LCD_BIAS_VOLTAGE_SOURCE_AVDD);
            DL_LCD_enableInternalBias(LCD);
        }
        DL_LCD_enable(LCD);
        uint32_t t = tick_ms; while (tick_ms - t < 200) {}                 // settle
        DL_LCD_clearInterruptStatus(LCD, DL_LCD_INTERRUPT_FRAME_START);
        uint32_t frames = 0, t0 = tick_ms;
        while (tick_ms - t0 < 2000) {
            if (DL_LCD_getRawInterruptStatus(LCD, DL_LCD_INTERRUPT_FRAME_START)) {
                DL_LCD_clearInterruptStatus(LCD, DL_LCD_INTERRUPT_FRAME_START); frames++;
            }
        }
        ps("CFG "); ps(c->name); ps(" div="); pd(((LCD->LCDCTL0 >> 11) & 31u) + 1u); ps(" ctl0=0x"); px(LCD->LCDCTL0); ps(" vctl=0x"); px(LCD->LCDVCTL);
        ps(" frames_2s="); pd(frames); ps("\n");
    }
    ps("LCD-SETUP DONE\n");
    for (;;) {}
}
