/* Drop detector baseline firmware: constants and where each comes from. Our own source, no vendor SDK code.
 */
#ifndef DD_CONFIG_H
#define DD_CONFIG_H

#define DD_FW_VERSION 3u                 /* field 8 high part, 0..127 (system/fielddata/apps/drop.json) */
#define DD_APP_ID 3u                     /* $FD app id for the drop schema (apps/drop.json) */

/* Trigger height: stored parameter, tenths of an inch, settable over the serial port (8.0 to 12.0 in). */
#define DD_HEIGHT_MIN_X10 80u
#define DD_HEIGHT_MAX_X10 120u
#define DD_HEIGHT_DEFAULT_X10 100u       /* 10 in, middle of the range: a decision of this firmware, reversible */

/* Free fall from rest: t = sqrt(2 h / g). 8 in = 203.5 ms, 12 in = 249.3 ms . */
#define DD_G_MM_S2 9807u                 /* standard gravity, mm/s^2 */
/* Minimum free-fall time accepted as a drop = this percent of the fall time for the stored height. Covers the
 * ADXL366 100 Hz sample spacing (10 ms) and interrupt latency. ESTIMATE: bench row, not measured. */
#define DD_FF_MIN_PCT 90u
/* Upper timeout only bounds how long we wait for the impact; a higher drop is never rejected . */
#define DD_FF_WAIT_TIMEOUT_MS 1200u
/* A tumbling object can read ~2 g in free fall, so an impact alone, with no free fall seen, is a "hit" event. */

/* Report window: LED, serial line, flash write. LED stays latched until reset . A second impact inside
 * the window is held as a pending flag and reported after it . */
#define DD_OUTQ_DEPTH 4u                 /* unprinted events kept while the journal write is held; a fifth is counted in lost_events */
#define DD_PERSIST_RETRY_MS 1000u        /* while an event waits for its record: maintain and rewrite this often (this firmware, reversible) */
#define DD_PERSIST_GIVEUP_MS 10000u      /* permanent flash failure: after this long the line goes out with flag bit 6 "not persisted" */
#define DD_FLAG_NOT_PERSISTED 64u        /* field 5 bit 6 (apps/drop.json): the id is not in the journal, a reset may reuse it */
#define DD_REPORT_WINDOW_MS 2000u        /* LED on for 2 s */
/* Battery under load must be above this before a flash erase (an estimate, not measured). */
#define DD_VINB_MIN_FOR_ERASE_MV 2400u
#define DD_VINB_INVALID_MV 0xFFFFu       /* the battery reader's answer when it has no valid conversion */
#define DD_VINB_MAX_VALID_MV 4400u       /* above one cell's 4.2 V plus the divider tolerance a reading is a fault, not a good cell */
#define DD_CHECKIN_PERSIST_EVERY 8u      /* check-in counter stored every 8th check-in; boot adds 8, so it never repeats (this firmware, reversible) */
#define DD_FLASH_ERASE_ATTEMPTS 3u       /* three bounded attempts, then wait for the next check-in */
#define DD_LOW_BATT_MV 2400u             /* low-battery flag threshold: same estimate, field 5 bit 1 */

/* Peak g: ADXL371 range +-200 g; at or above this the record carries the saturated flag and the value is a floor. */
#define DD_PEAK_G_SATURATED 200u

/* Event classes (field 5 bits 4 to 5, apps/drop.json). */
#define DD_CLASS_NONE 0u
#define DD_CLASS_DROP 1u
#define DD_CLASS_TIP_OVER 2u
#define DD_CLASS_HIT 3u

#endif
