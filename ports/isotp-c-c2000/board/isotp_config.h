/* isotp-c configuration for this port; takes the place of the library's own file (third-party/isotp-c is not edited).
 * Block size and separation time are variables, so one image can run every setting. */
#ifndef __ISOTP_CONFIG__
#define __ISOTP_CONFIG__
#include <stdint.h>
extern volatile uint8_t g_isotp_bs;    /* consecutive frames per block that this side asks for */
extern volatile uint8_t g_isotp_stmin; /* separation time in ms (0..127) that this side asks for */
#define ISO_TP_DEFAULT_BLOCK_SIZE   g_isotp_bs
#define ISO_TP_DEFAULT_ST_MIN       g_isotp_stmin
#define ISO_TP_MAX_WFT_NUMBER       1
#define ISO_TP_DEFAULT_RESPONSE_TIMEOUT 100
#define ISO_TP_FRAME_PADDING
#endif
