#include "stl.h"
volatile uint32_t stl_flow, stl_flow_inv;
void stl_flow_reset(void) { stl_flow = 0; stl_flow_inv = 0xFFFFFFFFu; }
void stl_flow_step(uint32_t id) { stl_flow += id; stl_flow_inv -= id; }
int  stl_flow_ok(uint32_t total) { return stl_flow == total && (uint32_t)(stl_flow + stl_flow_inv) == 0xFFFFFFFFu; }
