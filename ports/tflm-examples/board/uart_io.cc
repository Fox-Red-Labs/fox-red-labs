// LP-AM13E230 transport for app.cc: UC4 on PA0 (TX) and PA1 (RX), polled, 2,000,000 baud; the cycle counter is the Cortex-M33 DWT.
// The same file holds the board support the TFLM library needs: DebugLog and DebugVsnprintf (to the UART), the tick source for the profiler.
#include <stdint.h>
#include <stdio.h>
#include <stdarg.h>
extern "C" {
#include "device.h"
#include "ti_sdk_dl_config.h"
}
#ifndef CMSISNN_TESTS
#include "tensorflow/lite/micro/micro_time.h"
#endif
#define UART UART_0_INST
extern "C" int app_main(void);
extern "C" int io_rx(void) { while (DL_UART_isRXFIFOEmpty(UART)) {} return (uint8_t)DL_UART_receiveData(UART); }
extern "C" void io_tx(uint8_t c) { while (DL_UART_isTXFIFOFull(UART)) {} DL_UART_transmitData(UART, c); }
extern "C" void io_flush(void) { while (DL_UART_isBusy(UART)) {} }
extern "C" uint32_t io_cycles(void) { return DWT->CYCCNT; }
extern "C" void __cxa_pure_virtual() { for (;;) {} }
extern "C" int ti_uart_putc(int c) { io_tx((uint8_t)c); return c; }
extern "C" int ti_uart_printf(const char* format, ...) {
  char b[160]; va_list a; va_start(a, format); int n = vsnprintf(b, sizeof b, format, a); va_end(a);
  for (int i = 0; i < n && i < (int)sizeof b - 1; i++) io_tx(b[i]);
  io_flush(); return n;
}
#ifdef CMSISNN_TESTS
// Arm's CMSIS-NN unit tests: no TFLM logging or ticks
#elif defined(LOG_TO_UART)
extern "C" void DebugLog(const char* format, va_list args) {
  char b[160]; int n = vsnprintf(b, sizeof b, format, args);
  for (int i = 0; i < n && i < (int)sizeof b - 1; i++) io_tx(b[i]);
  io_flush();
}
extern "C" int DebugVsnprintf(char* b, size_t n, const char* f, va_list a) { return vsnprintf(b, n, f, a); }
#else
extern "C" void DebugLog(const char*, va_list) {}
extern "C" int DebugVsnprintf(char*, size_t, const char*, va_list) { return 0; }
#endif
#ifndef CMSISNN_TESTS
namespace tflite { namespace micro {
uint32_t ticks_per_second() { return 200000000; }
uint32_t GetCurrentTimeTicks() { return DWT->CYCCNT; }
}}
#endif
int main(void) {
  Device_Init();
  SYSCFG_DL_init();
#ifdef SRAM3_SBUS
  // SRAM3 (32 kB) is on the code bus at 0x00C18000 by default. After the SDK's start-up (it runs a 64-byte RAM function from SRAM3), move it
  // to the data bus where it follows the 96 kB block (0x20018000), so one arena can use 112 kB. Nothing but the arena lives there.
  DL_SYSCTL_setSRAM3BusMux(DL_SYSCTL_SRAM_SBUS);
#endif
  CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
  DWT->CYCCNT = 0;
  DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
#ifdef UTEST
  extern int upstream_main(int, char**);
  for (;;) {   // each 'g' from the host runs the example's own test program once
    while (io_rx() != 'g') {}
    int rc = upstream_main(0, 0);
    char s[40]; int n = snprintf(s, sizeof s, "\r\nUTEST-EXIT %d\r\n", rc);
    for (int i = 0; i < n; i++) io_tx(s[i]);
    io_flush();
  }
#else
  return app_main();
#endif
}
