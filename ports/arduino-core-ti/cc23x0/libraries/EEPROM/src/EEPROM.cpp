#include "EEPROM.h"
extern "C" {
#include <ti/drivers/NVS.h>
}
#include "ti_drivers_config.h"
#define BASE 0x0007F800UL   /* regionBase in the SysConfig file */
EEPROMClass EEPROM;
static uint8_t shadow[EEPROM_SIZE_BYTES];
static NVS_Handle nvs;

uint8_t EERef::operator*() const { return index >= 0 && index < EEPROM_SIZE_BYTES ? *(const volatile uint8_t *)(BASE + index) : 0; }

static bool commit(void)
{
  if (!nvs) { NVS_init(); nvs = NVS_open(CONFIG_NVS_0, NULL); if (!nvs) return false; }
  return NVS_write(nvs, 0, shadow, EEPROM_SIZE_BYTES, NVS_WRITE_ERASE | NVS_WRITE_POST_VERIFY) == NVS_STATUS_SUCCESS;
}
void EEPROMClass::putBytes(int idx, const uint8_t *data, unsigned n)
{
  if (idx < 0 || idx + n > EEPROM_SIZE_BYTES) return;
  bool diff = false;
  for (unsigned i = 0; i < n; i++) if (*(const volatile uint8_t *)(BASE + idx + i) != data[i]) { diff = true; break; }
  if (!diff) return;
  memcpy(shadow, (const void *)BASE, EEPROM_SIZE_BYTES);
  memcpy(shadow + idx, data, n);
  commit();
}
EERef &EERef::operator=(uint8_t in)
{
  if (index >= 0 && index < EEPROM_SIZE_BYTES) EEPROM.putBytes(index, &in, 1);
  return *this;
}
