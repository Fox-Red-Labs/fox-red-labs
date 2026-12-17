/* ThreadX options for the LP-MSPM0L1306 test image (included because the build defines TX_INCLUDE_USER_DEFINE_FILE).
 * TRIM=1 in build.sh adds -DTX_TRIM, the smaller kernel used for the size ladder. */
#ifndef TX_USER_H
#define TX_USER_H
#define TX_TIMER_TICKS_PER_SECOND   1000UL
#ifndef TX_LADDER_DEFAULT        /* size ladder: -DTX_LADDER_DEFAULT keeps upstream's defaults for the next two options */
#define TX_DISABLE_PREEMPTION_THRESHOLD
#define TX_DISABLE_NOTIFY_CALLBACKS
#endif
#ifndef TX_KEEP_TIMER_THREAD     /* size ladder: -DTX_KEEP_TIMER_THREAD keeps the system timer thread */
#define TX_TIMER_PROCESS_IN_ISR  /* no system timer thread: saves its 1,024-byte stack and 176-byte control block */
#endif
#ifdef TX_PERF
#define TX_MUTEX_ENABLE_PERFORMANCE_INFO
#define TX_QUEUE_ENABLE_PERFORMANCE_INFO
#endif
#ifdef TX_TRIM
#define TX_DISABLE_ERROR_CHECKING
#define TX_DISABLE_STACK_FILLING
#define TX_DISABLE_REDUNDANT_CLEARING
#define TX_MAX_PRIORITIES 32
#endif
#endif
