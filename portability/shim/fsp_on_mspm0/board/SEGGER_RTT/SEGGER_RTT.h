/* Stand-in for SEGGER's RTT API on the LP-MSPM0G3507: the up-channel is a RAM ring buffer (g_fr_rtt_up) a debugger can read, as with RTT.
   The LaunchPad has one UART to the host and the examples use it for their own traffic, so RTT text does not go out of it. */
#ifndef SEGGER_RTT_H
#define SEGGER_RTT_H
#include <stdint.h>
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
int SEGGER_RTT_printf(unsigned BufferIndex, const char *sFormat, ...);
unsigned SEGGER_RTT_Write(unsigned BufferIndex, const void *pBuffer, unsigned NumBytes);
unsigned SEGGER_RTT_Read(unsigned BufferIndex, void *pBuffer, unsigned BufferSize);
int SEGGER_RTT_HasKey(void);
extern char g_fr_rtt_up[1024]; extern volatile unsigned g_fr_rtt_wr;
#ifdef __cplusplus
}
#endif
#endif
