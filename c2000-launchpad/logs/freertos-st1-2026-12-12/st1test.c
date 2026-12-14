/* ST1 first-frame test for the FreeRTOS C28x port (TexasInstruments/c2000ware-FreeRTOS, kernel/FreeRTOS/Source/portable/CCS/C2000_C28x). LAUNCHXL-F2800137, runs from RAM.
 * A CPU timer 0 interrupt at T0_HZ records every time it is taken while the CPU is inside the port's assembly (portasm.asm):
 * that can only happen where the port's handler runs with interrupts enabled. Tasks are created and deleted all the time so
 * that "first switch-in of a new task" happens thousands of times. Console: SCI-A, 115200. */
#include "driverlib.h"
#include "device.h"
#include "FreeRTOS.h"
#include "task.h"
#ifndef T0_HZ
#define T0_HZ 50000UL
#endif
#ifndef RUN_S
#define RUN_S 30
#endif
extern void t0_isr(void), calib_loop(void), calib_end(void);
extern uint16_t portasm_start, portasm_end;                 /* link file: start and end of portasm.obj's code */
volatile uint32_t t0_entry_sp;
volatile uint16_t calib_have, pc_off;
volatile uint16_t calib_dump[20];
volatile uint32_t t0_count, nest_count, nest_other;
#define NPC 24
volatile uint32_t nest_pc[NPC];
volatile uint32_t nest_n[NPC];
volatile uint16_t nest_st1_and = 0xFFFF, nest_st1_or;
static volatile uint32_t created, done, bad, fail;
static volatile uint16_t minfree = 0xFFFF;
static TaskHandle_t sleeper_h;

__interrupt void t0_isr_c(void)
{
    uint16_t *sp = (uint16_t *)t0_entry_sp;
    uint16_t i;
    t0_count++;
    if (pc_off == 0) {
        if (!calib_have) { for (i = 0; i < 20; i++) calib_dump[i] = sp[(int)i - 20]; calib_have = 1; }
    } else {
        uint32_t pc = (uint32_t)sp[-(int)pc_off] | ((uint32_t)sp[1 - (int)pc_off] << 16);
        if (pc >= (uint32_t)&portasm_start && pc < (uint32_t)&portasm_end) {
            uint16_t st1 = sp[-(int)pc_off - 4];
            nest_count++; nest_st1_and &= st1; nest_st1_or |= st1;
            for (i = 0; i < NPC; i++) {
                if (nest_n[i] == 0 || nest_pc[i] == pc) { nest_pc[i] = pc; nest_n[i]++; break; }
            }
            if (i == NPC) nest_other++;
        }
    }
    Interrupt_clearACKGroup(INTERRUPT_ACK_GROUP1);
}

static void putc_(char c) { while (SCI_getTxFIFOStatus(SCIA_BASE) == SCI_FIFO_TX16) {} SCI_writeCharNonBlocking(SCIA_BASE, (uint16_t)c); }
static void puts_(const char *s) { while (*s) putc_(*s++); }
static void hex_(uint32_t v, int digits) { int i; for (i = digits - 1; i >= 0; i--) putc_("0123456789ABCDEF"[(v >> (4 * i)) & 15]); }
static void dec_(uint32_t v) { char b[11]; int n = 0; do { b[n++] = (char)('0' + v % 10); v /= 10; } while (v); while (n) putc_(b[--n]); }
static void kv(const char *k, uint32_t v) { puts_(k); dec_(v); }

static void slot(const char *what, TaskHandle_t h)
{   /* the four words below a task's saved top of stack: ST1, DP, critical nesting (2 words) */
    uint16_t *top = *(uint16_t **)h;
    puts_(what); puts_(" ST1="); hex_(top[-4], 4); puts_(" DP="); hex_(top[-3], 4); puts_(" nest="); hex_(top[-1], 4); hex_(top[-2], 4); puts_("\r\n");
}

static void short_task(void *p)
{
    uint16_t f;
    if ((uint32_t)p != created) bad++;
    f = (uint16_t)uxTaskGetStackHighWaterMark(NULL);
    if (f < minfree) minfree = f;
    done++;
    vTaskDelete(NULL);
}

static void sleeper(void *p) { (void)p; for (;;) vTaskDelay(3); }

static void creator(void *p)
{
    TickType_t next = 1000; uint16_t t = 0, i;
    (void)p;
    vTaskDelay(20);
    slot("F switched-out task", sleeper_h);
    for (;;) {
        for (i = 0; i < 6; i++) {
            created++;
            if (xTaskCreate(short_task, "s", 300, (void *)created, 3, NULL) != pdPASS) { created--; fail++; break; }
        }
        vTaskDelay(1);
        if (xTaskGetTickCount() >= next) {
            next += 1000; t++;
            kv("T t=", t); kv(" created=", created); kv(" done=", done); kv(" bad=", bad); kv(" fail=", fail);
            kv(" t0=", t0_count); kv(" nested=", nest_count); kv(" minfree=", minfree); puts_("\r\n");
            if (t >= RUN_S) {
                for (i = 0; i < NPC && nest_n[i]; i++) { puts_("N pc="); hex_(nest_pc[i], 6); kv(" n=", nest_n[i]); puts_("\r\n"); }
                puts_("S st1_and="); hex_(nest_st1_and, 4); puts_(" st1_or="); hex_(nest_st1_or, 4); kv(" other=", nest_other); puts_("\r\n");
                slot("F switched-out task", sleeper_h);
                puts_("END\r\n");
                for (;;) vTaskDelay(1000);
            }
        }
    }
}

void main(void)
{
    uint16_t k;
    Device_init();
    Device_initGPIO();
    GPIO_setPinConfig(GPIO_28_SCIA_RX); GPIO_setPinConfig(GPIO_29_SCIA_TX);
    GPIO_setDirectionMode(28, GPIO_DIR_MODE_IN); GPIO_setDirectionMode(29, GPIO_DIR_MODE_OUT);
    SCI_performSoftwareReset(SCIA_BASE);
    SCI_setConfig(SCIA_BASE, DEVICE_LSPCLK_FREQ, 115200, (SCI_CONFIG_WLEN_8 | SCI_CONFIG_STOP_ONE | SCI_CONFIG_PAR_NONE));
    SCI_enableFIFO(SCIA_BASE); SCI_resetTxFIFO(SCIA_BASE); SCI_enableModule(SCIA_BASE); SCI_resetChannels(SCIA_BASE);
    DINT;
    Interrupt_initModule();
    Interrupt_initVectorTable();
    puts_("\r\nB st1test ");
#ifdef ST1FIX
    puts_("image=fixed(0x8A1B)");
#else
    puts_("image=upstream(0x8A18)");
#endif
    kv(" t0_hz=", T0_HZ); puts_(" portasm="); hex_((uint32_t)&portasm_start, 6); putc_('-'); hex_((uint32_t)&portasm_end, 6); puts_("\r\n");

    Interrupt_register(INT_TIMER0, &t0_isr);
    Interrupt_enable(INT_TIMER0);
    CPUTimer_stopTimer(CPUTIMER0_BASE);
    CPUTimer_setPeriod(CPUTIMER0_BASE, DEVICE_SYSCLK_FREQ / T0_HZ);
    CPUTimer_setPreScaler(CPUTIMER0_BASE, 0);
    CPUTimer_reloadTimerCounter(CPUTIMER0_BASE);
    CPUTimer_setEmulationMode(CPUTIMER0_BASE, CPUTIMER_EMULATIONMODE_RUNFREE);
    CPUTimer_enableInterrupt(CPUTIMER0_BASE);
    CPUTimer_startTimer(CPUTIMER0_BASE);
    EINT;
    calib_loop();                      /* returns after one timer interrupt was taken inside it */
    DINT;
    puts_("C frame below SP at interrupt entry:");
    for (k = 0; k < 20; k++) { putc_(' '); hex_(calib_dump[k], 4); }
    puts_("\r\n");
    for (k = 0; k < 19; k++) {
        uint32_t v = (uint32_t)calib_dump[k] | ((uint32_t)calib_dump[k + 1] << 16);
        if (v >= (uint32_t)&calib_loop && v < (uint32_t)&calib_end) pc_off = 20 - k;
    }
    kv("C pc_off=", pc_off); puts_(" calib_loop="); hex_((uint32_t)&calib_loop, 6); puts_("\r\n");
    if (pc_off == 0) { puts_("STOP no return address found\r\nEND\r\n"); for (;;) {} }

    xTaskCreate(sleeper, "z", 300, NULL, 4, &sleeper_h);
    slot("F new task", sleeper_h);
    xTaskCreate(creator, "c", 400, NULL, 2, NULL);
    vTaskStartScheduler();
    for (;;) {}
}
