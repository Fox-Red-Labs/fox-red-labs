#ifndef _FDB_CFG_H_
#define _FDB_CFG_H_
#include <stdint.h>
extern void hal_printf(const char *fmt, ...);
#define FDB_USING_KVDB
#define FDB_USING_TSDB
#define FDB_USING_FAL_MODE
#ifndef FDB_WRITE_GRAN
#define FDB_WRITE_GRAN 64           /* bits; the MSPM0 main flash keeps an ECC code per 64-bit word, so a word is programmed once between erases */
#endif
#define FDB_PRINT(...)  hal_printf(__VA_ARGS__)
#endif
