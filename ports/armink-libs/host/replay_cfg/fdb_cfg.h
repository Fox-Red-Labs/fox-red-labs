#ifndef _FDB_CFG_H_
#define _FDB_CFG_H_
#include <stdint.h>
#include <stdio.h>
#define FDB_USING_KVDB
#define FDB_USING_FAL_MODE
#ifndef FDB_WRITE_GRAN
#define FDB_WRITE_GRAN 64
#endif
#define FDB_PRINT(...)  printf(__VA_ARGS__)
#endif
