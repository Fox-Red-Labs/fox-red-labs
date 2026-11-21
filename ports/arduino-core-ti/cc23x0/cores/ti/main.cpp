#include "Arduino.h"
extern "C" {
#include <ti/drivers/Board.h>
#include <NoRTOS.h>
}
int main(void)
{
  Board_init();
  NoRTOS_start();
  init();
  initVariant();
  setup();
  for (;;) {
    loop();
    yield();
  }
  return 0;
}
