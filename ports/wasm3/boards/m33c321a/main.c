#include "../../common/frl_hal.h"
#include "../../common/frl_wasm.h"
int main(void) {
    hal_init();
    for (;;) {                       // repeat; the log restarts each pass, the LED blinks 3 times each pass
        hal_log_reset();
        frl_wasm_main();
        hal_delay_ms(3000);
    }
}
