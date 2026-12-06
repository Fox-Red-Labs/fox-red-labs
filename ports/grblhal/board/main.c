/*
  main.c - start-up for the grblHAL driver on the TI AM13E230 (LP-AM13E230)

  Part of grblHAL. Licence: GNU GPL version 3 or later, as the grblHAL core.
*/

#include "device.h"
#include "ti_sdk_dl_config.h"
#include "grbl/grbllib.h"

int main (void)
{
    Device_Init();
    SYSCFG_DL_init();

    grbl_enter();   // does not return

    return 0;
}
