/* Pre-included before nanomodbus.h: cl2000's stdint.h has no 8-bit types. One octet per 16-bit word (0..255 stored), as in the CANopenNode port.
 * Not for files that include driverlib (hw.c): its hw_types.h defines its own uint8_t. */
#ifndef NMBS_C28X_H
#define NMBS_C28X_H
typedef unsigned char uint8_t;
typedef signed char int8_t;
#endif
