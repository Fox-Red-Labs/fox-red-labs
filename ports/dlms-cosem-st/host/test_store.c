/* The flash log on its own: wrap-around, oldest page dropped, order kept, a record cut short is skipped, a restart finds the write point. */
#include <stdio.h>
#include <stdlib.h>
#include "meter_port.h"
#include "meter_store.h"
static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL "); } else printf("ok   "); printf(__VA_ARGS__); printf("\n"); } while (0)
int main(void) {
  const uint32_t bytes = METER_STORE_PAGES * FLASH_PAGE_SIZE, slots = bytes / 16, per_page = FLASH_PAGE_SIZE / 16;
  remove("store-test.img"); host_flash_open("store-test.img", bytes); store_init(0);
  CHECK(store_count(REC_LOAD) == 0, "empty log reads 0 records");
  for (uint32_t i = 0; i < 40; i++) store_append(REC_LOAD, 1000 + i, 7 * i);
  meter_rec_t r; CHECK(store_count(REC_LOAD) == 40 && store_get(REC_LOAD, 0, &r) == 0 && r.a == 1000 && store_get(REC_LOAD, 39, &r) == 0 && r.a == 1039 && r.b == 273, "40 records in order, first 1000 last 1039");
  store_append(REC_STATE, 55, 66); CHECK(store_last(REC_STATE, &r) == 0 && r.a == 55 && r.b == 66 && store_count(REC_LOAD) == 40, "a state record is kept apart from load records");
  /* a restart finds the write point */
  store_init(0); CHECK(store_count(REC_LOAD) == 40 && store_last(REC_LOAD, &r) == 0 && r.a == 1039, "after a restart the 40 records and the newest are found");
  store_append(REC_LOAD, 1040, 0); CHECK(store_last(REC_LOAD, &r) == 0 && r.a == 1040 && store_count(REC_LOAD) == 41, "the next record goes after the newest");
  /* fill past the ring: the oldest page goes, never more */
  for (uint32_t i = 0; i < slots * 2; i++) store_append(REC_LOAD, 2000 + i, i);
  uint32_t n = store_count(REC_LOAD);
  CHECK(n >= slots - per_page && n < slots, "ring full: %u records kept of %u slots (between %u and %u: the oldest page goes, the rest stays)", n, slots, slots - per_page, slots - 1);
  store_get(REC_LOAD, 0, &r); uint32_t first = r.a; store_last(REC_LOAD, &r);
  CHECK(r.a == 2000 + slots * 2 - 1, "newest is the last one written (%u)", r.a);
  int mono = 1; uint32_t prev = 0; for (uint32_t i = 0; i < n; i++) { store_get(REC_LOAD, i, &r); if (i && r.a != prev + 1) mono = 0; prev = r.a; }
  CHECK(mono && prev - first + 1 == n, "kept records are consecutive from %u to %u", first, prev);
  CHECK(host_flash_erases >= 2, "pages were erased to make room: %u erases for %u records", host_flash_erases, slots * 2 + 41);
  /* a record cut short by a power loss: first doubleword written, commit doubleword not */
  uint32_t before = store_count(REC_LOAD); store_last(REC_LOAD, &r); uint32_t last = r.a;
  HAL_FLASH_Unlock();
  /* find the free slot: it is the one after the newest, programmed by hand with only its first doubleword */
  uint32_t used = 0; for (uint32_t s = 0; s < slots; s++) if (METER_FLASH_RD64(s * 16) != ~0ull) used++;
  uint32_t wp = 0; for (uint32_t s = 0; s < slots; s++) if (METER_FLASH_RD64(s * 16) == ~0ull && METER_FLASH_RD64(((s + slots - 1) % slots) * 16) != ~0ull) wp = s;
  HAL_FLASH_Program(FLASH_TYPEPROGRAM_DOUBLEWORD, wp * 16, 0x1122334455667788ull); HAL_FLASH_Lock();
  store_init(0);
  CHECK(store_count(REC_LOAD) == before && store_last(REC_LOAD, &r) == 0 && r.a == last, "a record cut short is skipped and the log still reads %u records", before);
  store_append(REC_LOAD, 9999, 1); CHECK(store_last(REC_LOAD, &r) == 0 && r.a == 9999 && store_count(REC_LOAD) == before + 1, "the next record goes after the cut one");
  (void)used;
  printf("STORE CHECK: %s (%d checks passed, %d failed)\n", fails ? "FAIL" : "PASS", checks - fails, fails);
  return fails != 0;
}
