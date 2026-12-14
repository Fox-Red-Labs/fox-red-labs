/* st_vc.h: the seams inside the layer. ST-facing code (st_tl.c, st_hal.c, st_main.c) and TI-facing code (st_vctrl.c) never include each other's headers:
 * ST's headers and TI's headers both define SUCCESS, TRUE and friends. */
#ifndef ST_VC_H
#define ST_VC_H
#include <stdint.h>
/* st_vctrl.c (TI side) */
void StVc_post(uint16_t opcode, uint8_t plen, const uint8_t *params);     /* a command from ST's code, any task; runs later in TI's BLE task */
void StVc_getAddr(uint8_t addr[6]);                                        /* the chip's Bluetooth address (zeros before the stack is up) */
void StVc_stackUp(void);                                                   /* TI side calls this when the BLE stack has finished starting */
/* st_tl.c (ST side) */
int StTl_BleEvent(uint8_t evtcode, const uint8_t *payload, uint8_t len);   /* an HCI event up to ST's code */
int StTl_CmdComplete(uint16_t opcode, const uint8_t *rparams, uint8_t rlen);
/* st_main.c / st_hal.c */
void StApp_wake(void);
void StApp_idleWait(void);                                                 /* block until StApp_wake or 100 ms */
void StApp_waitStackUp(void);
void StApp_start(void);                                                    /* called from TI's app_main once the stack is up */
void StHal_init(void);
/* st_test.c: test options (-DST_CONSOLE, -DFR_PB_SCRIPT=<s>); the calls are empty without them */
void StTest_init(void);
void StTest_link(int up);                                                   /* the link came up or went down (the scripted SW2 press counts from it) */
void StCon_write(const char *s, uint32_t n);
void StCon_line(const char *tag, uint32_t a, uint32_t b, uint32_t c);   /* "@tag a b c" in decimal, no printf */
void StVc_stats(uint32_t v[8]);                                        /* TI side: ICall heap total, free, largest free */
#endif
