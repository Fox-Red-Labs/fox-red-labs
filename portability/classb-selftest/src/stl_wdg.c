#include "stl.h"
#define MAGIC 0x57444754u   /* "WDGT" */
__attribute__((weak)) void stl_port_marker_load(stl_wdg_marker_t *m) { (void)m; }
__attribute__((weak)) void stl_port_marker_store(const stl_wdg_marker_t *m) { (void)m; }
stl_status_t stl_wdg_selftest(stl_wdg_marker_t *m) {
  stl_port_marker_load(m);
  if (m->magic == MAGIC && m->magic_inv == ~MAGIC) {            /* second boot: we set the marker, the watchdog should have reset us */
    m->magic = 0; m->magic_inv = 0; stl_port_marker_store(m);
    return stl_port_reset_was_wdt() ? STL_PASS : STL_FAIL;
  }
  m->magic = MAGIC; m->magic_inv = ~MAGIC; stl_port_marker_store(m);
  stl_port_wdg_arm_short();
  for (volatile uint32_t i = 0; i < 0x00FFFFFFu; i++) { }        /* never fed: the reset comes long before this ends */
  m->magic = 0; m->magic_inv = 0; stl_port_marker_store(m);
  return STL_FAIL;                                                /* still alive: the watchdog did not reset */
}
