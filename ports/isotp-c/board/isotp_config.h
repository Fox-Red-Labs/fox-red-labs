/*
 * isotp-c configuration for this port. Replaces the library's own isotp_config.h (upstream's is left untouched in
 * third-party/isotp-c): the block size and separation time the receiver asks for are variables, so one image can run every setting.
 * build.sh copies the library sources next to this file, so that "#include "isotp_config.h"" finds this one.
 */
#ifndef __ISOTP_CONFIG__
#define __ISOTP_CONFIG__
#include <stdint.h>
extern volatile uint8_t g_isotp_bs;    /* block size in the flow-control frames this side sends (CFs per block) */
extern volatile uint8_t g_isotp_stmin; /* separation time in ms (0..127) in the flow-control frames this side sends */
#define ISO_TP_DEFAULT_BLOCK_SIZE   g_isotp_bs
#define ISO_TP_DEFAULT_ST_MIN       g_isotp_stmin
#define ISO_TP_MAX_WFT_NUMBER       1
#define ISO_TP_DEFAULT_RESPONSE_TIMEOUT 100
#define ISO_TP_FRAME_PADDING
#endif
