// Entry for TI's FreeRTOS main(): init the board, set the stack floor for uLisp's depth check, then run the sketch's setup() and loop().
#include "Arduino.h"
#include "frl_hal.h"
void setup(void);
void loop(void);
extern "C" void *mainThread(void *) {
  char here;
  frl_stack_floor = (uint32_t)&here - (FRL_THREAD_STACK - 1024u);   // the thread's stack is FRL_THREAD_STACK bytes; 1 kB for the frames above this one
  hal_init();
  setup();
  for (;;) loop();
}
