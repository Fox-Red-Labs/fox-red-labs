// Preincluded (--preinclude) into the library files only. The C28x has no 8-bit type; FOC_math.c uses uint8_t for a sector number 1..6,
// so an unsigned char (16 bits here) does the same job. Do not preinclude this into a file that includes driverlib (it defines uint8_t itself).
typedef unsigned char uint8_t;
