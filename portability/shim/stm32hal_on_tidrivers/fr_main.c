/* Runs the ST program's main() (renamed st_main by the build) in the SDK's FreeRTOS main thread.
 * The SDK's main_freertos.c calls Board_init() and starts the scheduler; this is the mainThread it creates. */
#include <stddef.h>
#include <FreeRTOS.h>
#include <task.h>

extern int st_main(void);

void *mainThread(void *arg0)
{
    (void)arg0;
    st_main();
    /* An ST main() that returns: sleep for ever (a spinning main thread would starve the idle task and standby). */
    for (;;) {
        vTaskDelay(portMAX_DELAY);
    }
}
