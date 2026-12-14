/* Journal in two flash sectors, one 8-byte word per record.
 * Records: P = trigger height and setting version; E = event id, drop count, check-in counter and the latched flag.
 * Every record is ONE flash word, so writing during an event is word-only: no erase, and a torn word fails its CRC16
 * and is skipped (the previous record wins). Word 0 of a sector is its header (generation, written LAST: it commits the sector).
 * Rollover: the spare sector is kept erased (dd_store_maintain, at boot and at check-in, battery above the erase limit).
 * A full active sector is replaced by writing the carried-over records into the erased spare, then the header; a reset at
 * any point leaves the old sector valid. Nothing is erased while the cell is weak. */
#ifndef DD_STORE_H
#define DD_STORE_H
#include <stdint.h>
#include "dd_core.h"
#define DD_SECTOR_BYTES 1024u
#define DD_SECTOR_WORDS (DD_SECTOR_BYTES / 8u)      /* word 0 = header, words 1.. = records */
#define DD_JOURNAL_BYTES (2u * DD_SECTOR_BYTES)
#define DD_HDR_MAGIC 0x44444A31u                      /* "DDJ1" */
typedef struct {            /* flash access, implemented by the board (or a RAM array in the host test) */
    void (*read)(uint32_t off, void *dst, uint32_t n);    /* off 0 .. DD_JOURNAL_BYTES-1 */
    int (*erase)(uint32_t sector);                        /* sector 0 or 1; 0 = ok */
    int (*program64)(uint32_t off, const uint32_t w[2]);  /* one 8-byte flash word; 0 = ok */
    uint16_t (*batt_mv)(void);                            /* VIN_B under load, checked before an erase */
} dd_flash_t;
uint32_t dd_crc32(const void *p, uint32_t n);
int dd_store_load(const dd_flash_t *f, dd_saved_t *s);        /* 1 = found a valid record (P and/or E) */
int dd_store_save_params(const dd_flash_t *f, const dd_params_t *p);   /* one word; 0 ok, <0 error */
int dd_store_save_event(const dd_flash_t *f, const dd_saved_t *s);     /* one word; 0 ok, <0 error */
/* Boot and check-in housekeeping: format a blank chip, erase a dirty or retired spare. 0 ok, 1 erase deferred
 * (battery low), <0 flash failed. The only place an erase happens. */
int dd_store_maintain(const dd_flash_t *f);
int dd_store_free_words(const dd_flash_t *f);   /* record words left in the active sector (-1 if none valid); 0 = the next write rolls over */
/* Store the context's persistent state if it changed. Never keeps a snapshot: on failure persist_needed stays set, so the
 * retry rebuilds the record from the CURRENT context and only the newest state is ever written. Returns the store status. */
int dd_persist(const dd_flash_t *f, dd_ctx_t *c);
/* An event line waits for its record: a printed id is always a stored id (the report is late, never repeated). */
/* Event service (host tested, used by main.c): the line waits for its record, a held event is retried (maintain, then rewrite) every
 * DD_PERSIST_RETRY_MS and at every check-in, and after DD_PERSIST_GIVEUP_MS of permanent failure it goes out with DD_FLAG_NOT_PERSISTED. */
typedef struct { int holding; uint32_t since, next_try; } dd_hold_t;
/* Next event ready to print: 0 none (nothing queued, or held waiting for its record), 1 persisted, 2 given up (flags carry bit 6). */
int dd_next_event(const dd_flash_t *f, dd_ctx_t *c, dd_hold_t *h, uint32_t now, dd_event_t *e);
/* Check-in request: forces the persist retry first. -1 = ERR BUSY (an event is still held), else 0 and the check-in is queued;
 * *maint gets the maintain status (the only erase point). */
int dd_checkin_service(const dd_flash_t *f, dd_ctx_t *c, dd_hold_t *h, uint32_t now, int *maint);
#define DD_ST_NOT_READY (-4)    /* no valid sector: run dd_store_maintain */
#define DD_ST_NO_SPARE (-5)     /* active sector full and the spare is not erased: wait for maintain */
#define DD_ST_PROGRAM (-3)
#endif
