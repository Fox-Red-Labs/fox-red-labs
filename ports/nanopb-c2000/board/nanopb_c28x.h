/* Pre-included before the nanopb files and the generated code: cl2000's stdint.h has no 8-bit types, and nanopb's generator writes
 * uint8_t and int8_t for fields with int_size IS_8. One octet per 16-bit word, as in the nanoMODBUS and CANopenNode ports on this chip.
 * Not for files that include driverlib (hw.c): its hw_types.h defines its own uint8_t. */
#ifndef NANOPB_C28X_H
#define NANOPB_C28X_H
typedef unsigned char uint8_t;
typedef signed char int8_t;
#endif
