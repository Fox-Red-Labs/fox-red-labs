/* CMSIS-RTOS v1 header of ST's FreeRTOS package (Middlewares/Third_Party/FreeRTOS/Source/CMSIS_RTOS/cmsis_os.h), plus the one change
 * that ST's wrapper source (cmsis_os.c, kernel 10.3) needs on the 11.x kernel in TI's MSPM0 SDK: since kernel 10.4 the task-notification
 * calls take an array index, which ST's cmsis_os.c does not pass. This wrapper maps the four-argument calls to index 0.
 * Put this folder before ST's CMSIS_RTOS folder on the include path; ST's file is used as it is. */
#ifndef FR_CMSIS_OS_V1_SHIM_H
#define FR_CMSIS_OS_V1_SHIM_H
#include_next "cmsis_os.h"
#include "task.h"
/* a call with the old argument count gets index 0; a call with the new count (task.h's own macros, newer code) is left alone */
#define FR_GN_PICK_(_1, _2, _3, _4, _5, _6, NAME, ...) NAME
#define FR_GN_(n, ...) FR_GN_PICK_(__VA_ARGS__, n##_6, n##_5, n##_4, n##_3, n##_2, n##_1)
#define FR_GNOTE_5(...) (xTaskGenericNotify)(__VA_ARGS__)
#define FR_GNOTE_4(h, v, a, p) (xTaskGenericNotify)((h), tskDEFAULT_INDEX_TO_NOTIFY, (v), (a), (p))
#define xTaskGenericNotify(...) FR_GN_(FR_GNOTE, __VA_ARGS__)(__VA_ARGS__)
#define FR_GNOTEI_6(...) (xTaskGenericNotifyFromISR)(__VA_ARGS__)
#define FR_GNOTEI_5(h, v, a, p, w) (xTaskGenericNotifyFromISR)((h), tskDEFAULT_INDEX_TO_NOTIFY, (v), (a), (p), (w))
#define xTaskGenericNotifyFromISR(...) FR_GN_(FR_GNOTEI, __VA_ARGS__)(__VA_ARGS__)
#endif
