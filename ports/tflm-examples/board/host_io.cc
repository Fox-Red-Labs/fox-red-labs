// Mac transport for app.cc: the same command frames over stdin and stdout.
#include <stdio.h>
#include <stdint.h>
extern "C" int app_main(void);
extern "C" int io_rx(void) { return getchar(); }
extern "C" void io_tx(uint8_t b) { putchar(b); }
extern "C" void io_flush(void) { fflush(stdout); }
extern "C" uint32_t io_cycles(void) { return 0; }
extern "C" void DebugLog(const char* f, va_list a) { vfprintf(stderr, f, a); }
extern "C" int DebugVsnprintf(char* b, size_t n, const char* f, va_list a) { return vsnprintf(b, n, f, a); }
int main() { return app_main(); }
