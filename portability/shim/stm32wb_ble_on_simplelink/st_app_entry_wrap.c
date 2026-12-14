/* st_app_entry_wrap.c: compiles ST's app_entry.c, unchanged, with a smaller mailbox event pool.
 * ST's file sizes the pool from CFG_TLBLE_EVT_QUEUE_LENGTH (5 in the application's app_conf.h: 1,340 bytes of RAM). On an STM32WB the pool holds
 * the radio core's events; here events come from st_tl.c's own pool and ST's pool is never read. This wrapper includes ST's header first (its
 * include guard then keeps the later include from redefining anything), replaces the one constant, and includes ST's file by its full path
 * (the build passes it as ST_APP_ENTRY_C). Zero lines change in ST's files; the line count the build prints stays 0. */
#include "app_conf.h"
#undef CFG_TLBLE_EVT_QUEUE_LENGTH
#ifndef ST_EVT_QUEUE_LENGTH
#define ST_EVT_QUEUE_LENGTH 1
#endif
#define CFG_TLBLE_EVT_QUEUE_LENGTH ST_EVT_QUEUE_LENGTH
#include ST_APP_ENTRY_C
