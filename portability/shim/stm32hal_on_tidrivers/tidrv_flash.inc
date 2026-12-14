/* HAL_FLASH_* on the TI Drivers NVS region SysConfig set aside (CONFIG_NVS_0: 16 kB at 0xC0000 in boards/cc2755p10/st.syscfg).
 * ST's flash address (0x08000000 and up) wraps into that region: offset = (address - 0x08000000) modulo the region size. An address inside the region
 * itself (its memory-mapped base) is used as it is. Any other address returns HAL_ERROR: the program image is never touched.
 * Pages are the flash sector size (FLASH_PAGE_SIZE, 2048). Programming is by double word (8 bytes), word (4) or half word (2) at an aligned address. */
static NVS_Handle g_nvs; static NVS_Attrs g_nvs_attr; static uint32_t flash_err;
static const uint8_t ti_nvs_idx[] = { FR_TI_NVS_LIST };
static int nvs_ready(void) {
  if (g_nvs) return 1;
  if (!FR_N_NVS) return 0;
  NVS_init(); NVS_Params p; NVS_Params_init(&p); g_nvs = NVS_open(ti_nvs_idx[0], &p);
  if (g_nvs) NVS_getAttrs(g_nvs, &g_nvs_attr);
  return g_nvs != NULL;
}
uint32_t fr_flash_base(void) { return nvs_ready() ? (uint32_t)(uintptr_t)g_nvs_attr.regionBase : 0u; }
static int flash_off(uint32_t addr, uint32_t *off) {
  if (!nvs_ready()) return 0;
  uint32_t base = (uint32_t)(uintptr_t)g_nvs_attr.regionBase, size = (uint32_t)g_nvs_attr.regionSize;
  if (addr >= base && addr < base + size) { *off = addr - base; return 1; }
  if (addr >= 0x08000000u && addr < 0x0A000000u) { *off = (addr - 0x08000000u) % size; return 1; }
  return 0;
}
/* Flash is locked until HAL_FLASH_Unlock, as ST's is: erase and program return HAL_ERROR (error code 4, write protection) while locked. */
static uint8_t flash_unlocked;
HAL_StatusTypeDef HAL_FLASH_Unlock(void) { if (!nvs_ready()) return HAL_ERROR; flash_unlocked = 1u; return HAL_OK; }
HAL_StatusTypeDef HAL_FLASH_Lock(void) { flash_unlocked = 0u; return HAL_OK; }
uint32_t HAL_FLASH_GetError(void) { return flash_err; }
/* The whole request is checked (tc_flash_erase_ok) before any sector is erased: a mass-erase type, NbPages 0 or a range that would run past the region
 * returns HAL_ERROR and touches nothing. Pages count from the flash window start; the first page maps into the region the way an address does. */
HAL_StatusTypeDef HAL_FLASHEx_Erase(FLASH_EraseInitTypeDef *e, uint32_t *pageError) {
  if (pageError) *pageError = 0xFFFFFFFFu;
  if (!e || !nvs_ready()) return HAL_ERROR;
  if (!flash_unlocked) { flash_err = 4u; return HAL_ERROR; }
  uint32_t sec = (uint32_t)g_nvs_attr.sectorSize, size = (uint32_t)g_nvs_attr.regionSize, off;
  if (!tc_flash_erase_ok(e->TypeErase, e->Page, e->NbPages, sec, size, &off)) { flash_err = 1u; if (pageError) *pageError = e->Page; return HAL_ERROR; }
  for (uint32_t i = 0; i < e->NbPages; i++) {
    if (NVS_erase(g_nvs, off + i * sec, sec) != NVS_STATUS_SUCCESS) { flash_err = 1u; if (pageError) *pageError = e->Page + i; return HAL_ERROR; }
  }
  return HAL_OK;
}
HAL_StatusTypeDef HAL_FLASH_Program(uint32_t type, uint32_t addr, uint64_t data) {
  uint32_t off, len = type == FLASH_TYPEPROGRAM_DOUBLEWORD ? 8u : type == FLASH_TYPEPROGRAM_WORD ? 4u : type == FLASH_TYPEPROGRAM_HALFWORD ? 2u : 0u;
  if (!flash_unlocked) { flash_err = 4u; return HAL_ERROR; }
  if (!len || !flash_off(addr, &off) || !tc_flash_program_ok(len, off, (uint32_t)g_nvs_attr.regionSize)) { flash_err = 1u; return HAL_ERROR; }
  uint8_t b[8]; memcpy(b, &data, 8);
  if (NVS_write(g_nvs, off, b, len, 0) != NVS_STATUS_SUCCESS) { flash_err = 1u; return HAL_ERROR; }
  return HAL_OK;
}
