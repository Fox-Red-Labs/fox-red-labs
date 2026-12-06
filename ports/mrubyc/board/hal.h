/* mruby/c hardware layer for the LP-MSPM0L2228 (Cortex-M0+). Starts from third-party/mrubyc/hal/minimal.h.
   Tick: SysTick at 1 kHz calls mrbc_tick() (board.c). Console: UART0 (hal.c). Interrupts: PRIMASK. Idle: WFI. */
#ifndef MRBC_SRC_HAL_H_
#define MRBC_SRC_HAL_H_

#define MRBC_SCHEDULER_EXIT 1               /* mrbc_run() returns when every task has finished */
#define MRBC_TICK_UNIT 1                    /* ms per tick */
#define MRBC_TIMESLICE_TICK_COUNT 10        /* ms a task runs before the scheduler may switch */

#ifdef __cplusplus
extern "C" {
#endif
void mrbc_tick(void);

#define mrbc_hal_init()        ((void)0)
#define mrbc_hal_enable_irq()  __asm volatile("cpsie i" ::: "memory")
#define mrbc_hal_disable_irq() __asm volatile("cpsid i" ::: "memory")
#define mrbc_hal_idle_cpu()    __asm volatile("wfi" ::: "memory")

int mrbc_hal_write(int fd, const void *buf, int nbytes);
int mrbc_hal_flush(int fd);
void mrbc_hal_abort(const char *s);

#define hal_init()               mrbc_hal_init()
#define hal_enable_irq()         mrbc_hal_enable_irq()
#define hal_disable_irq()        mrbc_hal_disable_irq()
#define hal_idle_cpu()           mrbc_hal_idle_cpu()
#define hal_write(fd,buf,nbytes) mrbc_hal_write(fd,buf,nbytes)
#define hal_flush(fd)            mrbc_hal_flush(fd)
#define hal_abort(s)             mrbc_hal_abort(s)
#ifdef __cplusplus
}
#endif
#endif
