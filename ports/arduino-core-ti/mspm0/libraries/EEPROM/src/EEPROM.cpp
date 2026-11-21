#include "EEPROM.h"
#include <ti/driverlib/driverlib.h>
#include <ti/devices/msp/msp.h>
#define BASE 0x0001FC00UL
#define SECTOR 1024
EEPROMClass EEPROM;
static uint8_t shadow[SECTOR];

uint8_t EERef::operator*() const { return index >= 0 && index < SECTOR ? *(const volatile uint8_t *)(BASE + index) : 0; }

/* Rewrite the sector from shadow[]. Returns false if the flash controller refused. */
static bool commit(void)
{
  uint32_t primask = __get_PRIMASK();
  __disable_irq();
  DL_FlashCTL_unprotectSector(FLASHCTL, BASE, DL_FLASHCTL_REGION_SELECT_MAIN);
  bool ok = DL_FlashCTL_eraseMemoryFromRAM(FLASHCTL, BASE, DL_FLASHCTL_COMMAND_SIZE_SECTOR) != DL_FLASHCTL_COMMAND_STATUS_FAILED;
  for (uint32_t off = 0; ok && off < SECTOR; off += 8) {
    DL_FlashCTL_unprotectSector(FLASHCTL, BASE, DL_FLASHCTL_REGION_SELECT_MAIN);
    ok = DL_FlashCTL_programMemoryFromRAM64WithECCGenerated(FLASHCTL, BASE + off, (uint32_t *)&shadow[off]) != DL_FLASHCTL_COMMAND_STATUS_FAILED;
  }
  if (!primask) __enable_irq();
  return ok;
}
void EEPROMClass::putBytes(int idx, const uint8_t *data, unsigned n)
{
  if (idx < 0 || idx + n > SECTOR) return;
  bool diff = false;
  for (unsigned i = 0; i < n; i++) if (*(const volatile uint8_t *)(BASE + idx + i) != data[i]) { diff = true; break; }
  if (!diff) return;
  memcpy(shadow, (const void *)BASE, SECTOR);
  memcpy(shadow + idx, data, n);
  commit();
}
EERef &EERef::operator=(uint8_t in)
{
  if (index >= 0 && index < SECTOR) EEPROM.putBytes(index, &in, 1);
  return *this;
}
