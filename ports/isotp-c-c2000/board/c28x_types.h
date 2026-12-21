/* Included ahead of every isotp-c source (--preinclude). cl2000's stdint.h has no 8-bit types, because a char is 16 bits here.
 * One octet sits in one 16-bit word; bits 8 to 15 are not part of it, and the CAN driver must mask them off. */
#ifndef C28X_TYPES_H
#define C28X_TYPES_H
#include <stdint.h>
typedef unsigned char uint8_t;
#endif
