#ifndef _FDB_CFG_H_
#define _FDB_CFG_H_
#include <stdint.h>
extern void hal_printf(const char *fmt, ...);

#define FDB_USING_KVDB
#define FDB_USING_TSDB
#define FDB_USING_FAL_MODE
#ifndef FDB_WRITE_GRAN
#define FDB_WRITE_GRAN 8            /* bits; set by build.sh (GRAN=8, 32 or 64) */
#endif
#define FDB_PRINT(...)  hal_printf(__VA_ARGS__)
#endif
