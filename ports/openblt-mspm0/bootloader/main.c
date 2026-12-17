/* OpenBLT bootloader for the LP-MSPM0G5187: SysConfig sets the clocks and the UART, then OpenBLT's polling loop runs. */
#include "ti_msp_dl_config.h"
#include "boot.h"

int main(void)
{
  SYSCFG_DL_init();
  BootInit();
  while (1)
  {
    BootTask();
  }
}
