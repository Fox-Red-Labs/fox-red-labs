#include "stl_st_names.h"
/* The configured test areas and slices; the application sets these once (see board/main.c). */
extern volatile uint32_t *stl_cfg_ram_base; extern uint32_t stl_cfg_ram_words, stl_cfg_ram_chunk;
extern const uint32_t *stl_cfg_flash_start, *stl_cfg_flash_end; extern uint32_t stl_cfg_flash_ref, stl_cfg_flash_slice;
extern uint32_t stl_cfg_clock_expect_hz, stl_cfg_clock_tol_ppm;
extern uint32_t *stl_cfg_stack_bottom; extern uint32_t stl_cfg_stack_words;
stl_wdg_marker_t stl_wdg_marker __attribute__((section(".TI.noinit")));
static uint32_t cursor; static stl_crc_run_t crun;
ClassBTestStatus STL_StartUpCPUTest(void) { return stl_cpu_test(); }
ClassBTestStatus STL_RunTimeCPUTest(void) { return stl_cpu_test(); }
ClassBTestStatus STL_FullRamMarchC(void) { return stl_ram_march_c_full(stl_cfg_ram_base, stl_cfg_ram_words); }
ClassBTestStatus STL_TranspMarchC(void) { return stl_ram_march_c_transparent(stl_cfg_ram_base, stl_cfg_ram_words, stl_cfg_ram_chunk, &cursor); }
void STL_FlashCrc32Init(void) { stl_crc_run_init(&crun, stl_cfg_flash_start, stl_cfg_flash_end); }
ClassBTestStatus STL_crc32Run(void) { return stl_crc_run_step(&crun, stl_cfg_flash_slice, stl_cfg_flash_ref); }
ClassBTestStatus STL_MainClockTest(void) { return stl_clock_judge(stl_port_clock_hz(), stl_cfg_clock_expect_hz, stl_cfg_clock_tol_ppm); }
ClassBTestStatus STL_WDGSelfTest(void) { return stl_wdg_selftest(&stl_wdg_marker); }
ClassBTestStatus STL_CheckStack(void) { return stl_stack_check(stl_cfg_stack_bottom, stl_cfg_stack_words); }
