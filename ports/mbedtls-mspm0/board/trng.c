/* Entropy source for Mbed TLS: the MSPM0L2228's true random-number generator, 32 bits per capture (SysConfig sets divide-by-2, normal function, decimation 4, as TI's AES examples do). */
#include <stddef.h>
#include <stdint.h>
#include "ti_msp_dl_config.h"
#include "mbedtls/entropy.h"

volatile uint32_t gTrngWords, gTrngFail;

int mbedtls_hardware_poll(void *data, unsigned char *output, size_t len, size_t *olen)
{
    size_t n = 0; (void) data;
    while (n < len) {
        uint32_t spin = 0;
        while (!DL_TRNG_isCaptureReady(TRNG)) { if (++spin > 4000000u) { gTrngFail++; *olen = n; return MBEDTLS_ERR_ENTROPY_SOURCE_FAILED; } }
        if (DL_TRNG_isHealthTestFail(TRNG)) { gTrngFail++; DL_TRNG_clearInterruptStatus(TRNG, DL_TRNG_INTERRUPT_CAPTURE_RDY_EVENT); *olen = n; return MBEDTLS_ERR_ENTROPY_SOURCE_FAILED; }
        uint32_t w = DL_TRNG_getCapture(TRNG);
        DL_TRNG_clearInterruptStatus(TRNG, DL_TRNG_INTERRUPT_CAPTURE_RDY_EVENT);
        gTrngWords++;
        for (int i = 0; i < 4 && n < len; i++) { output[n++] = (unsigned char) (w & 0xFF); w >>= 8; }
    }
    *olen = len;
    return 0;
}
