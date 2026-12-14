/* What an M33 brings that ST's M4 code assumes or U5/L5/H5 code expects, measured on the LP-MSPM33C321A. Rows "F<n> <row> PASS|FAIL|INFO <detail>"; written to the UART and to the
   RAM buffer fr_log (run_mspm33.sh). Nothing here touches a header pin. Contents: reset state (TrustZone, FPU, priority grouping, VTOR, CCR), the vector table the SDK ships
   (no MemManage, BusFault or UsageFault slot), MPU regions through CMSIS, bit-band addresses, unaligned access, FPU context across an interrupt, nested interrupts with
   ST's priority grouping. */
#include <stdio.h>
#include "ti_msp_dl_config.h"

char fr_log[6144]; volatile uint32_t fr_log_n; volatile uint32_t fr_done;
static UART_HandleTypeDef huart = { .Instance = USART1, .Init = { 115200, UART_WORDLENGTH_8B, UART_STOPBITS_1, UART_PARITY_NONE, UART_MODE_TX_RX, 0, 0 } };
static void out(const char *s) {
  uint32_t n = (uint32_t)strlen(s);
  for (uint32_t i = 0; i < n && fr_log_n < sizeof fr_log - 1; i++) fr_log[fr_log_n++] = s[i];
  HAL_UART_Transmit(&huart, (const uint8_t *)s, (uint16_t)n, 1000);
}
static char line[320];
#define REPORT(n, row, ok, ...) do { int ok_ = (int)(ok), l = snprintf(line, sizeof line, "F%d %s %s ", n, row, ok_ == 2 ? "INFO" : ok_ ? "PASS" : "FAIL"); \
  l += snprintf(line + l, sizeof line - l, __VA_ARGS__); snprintf(line + l, sizeof line - l, "\r\n"); out(line); } while (0)

/* ---- reset state, read before anything of the layer's runs ---- */
static uint32_t s_cpuid, s_cpacr, s_fpccr, s_ccr, s_vtor0, s_aircr0, s_sau_type, s_sau_ctrl, s_mpu_type, s_idpfr1, s_control, s_shcsr0, s_tt_flash, s_tt_sram, s_tt_per, s_tt_sper;
static uint32_t tt(const void *p) { uint32_t r; __asm volatile("tt %0, %1" : "=r"(r) : "r"(p)); return r; }

/* ---- RAM vector table: the SDK's table has no MemManage, BusFault or UsageFault slot (entries 4 to 6 are 0), so a program that enables those faults moves the table (SCB->VTOR) ---- */
static uint32_t ram_vt[96] __attribute__((aligned(512)));
static volatile uint32_t flt_mem, flt_bus, flt_use, flt_hard, flt_cfsr, flt_mmfar, flt_bfar, skip_mode;
static void fault_common(uint32_t *frame, uint32_t kind) {
  flt_cfsr = SCB->CFSR; flt_mmfar = SCB->MMFAR; flt_bfar = SCB->BFAR;
  SCB->CFSR = flt_cfsr;                                       /* write 1 to clear */
  if (kind == 4) flt_mem++; else if (kind == 5) flt_bus++; else if (kind == 6) flt_use++; else flt_hard++;
  if (skip_mode == 1) frame[6] += 2u;                         /* a 16-bit load or store: step over it */
  else if (skip_mode == 2) frame[6] = frame[5] & ~1u;         /* a fetch fault in a called function: return to the caller (LR) */
}
__attribute__((naked)) static void h_fault_mem(void) { __asm volatile("tst lr, #4\n ite eq\n mrseq r0, msp\n mrsne r0, psp\n movs r1, #4\n b fault_common_c"); }
__attribute__((naked)) static void h_fault_bus(void) { __asm volatile("tst lr, #4\n ite eq\n mrseq r0, msp\n mrsne r0, psp\n movs r1, #5\n b fault_common_c"); }
__attribute__((naked)) static void h_fault_use(void) { __asm volatile("tst lr, #4\n ite eq\n mrseq r0, msp\n mrsne r0, psp\n movs r1, #6\n b fault_common_c"); }
__attribute__((used)) void fault_common_c(uint32_t *frame, uint32_t kind) { fault_common(frame, kind); }
static void vt_install(void) {
  memcpy(ram_vt, (const void *)SCB->VTOR, 69u * 4u);
  ram_vt[4] = (uint32_t)h_fault_mem | 1u; ram_vt[5] = (uint32_t)h_fault_bus | 1u; ram_vt[6] = (uint32_t)h_fault_use | 1u;
  SCB->VTOR = (uint32_t)ram_vt; __DSB(); __ISB();
  SCB->SHCSR |= SCB_SHCSR_MEMFAULTENA_Msk | SCB_SHCSR_BUSFAULTENA_Msk | SCB_SHCSR_USGFAULTENA_Msk;
}
static uint32_t try_read(uint32_t addr, uint32_t *v) {        /* a 16-bit load: the handler steps over it when it faults */
  uint32_t b = flt_bus + flt_hard + flt_mem, val = 0xDEADBEEFu; skip_mode = 1;
  __asm volatile("ldr %0, [%1]" : "=l"(val) : "l"(addr) : "memory"); __DSB(); __ISB();
  skip_mode = 0; *v = val; return (flt_bus + flt_hard + flt_mem) != b;
}
__attribute__((noinline)) static void hard_catch(void) { }

/* ---- nested interrupts ---- */
static volatile uint32_t ord[16], ord_n, in_low, nested_seen, hi_runs, lo_runs, hi_entry_cyc, lo_entry_cyc, lo_exit_cyc;
static volatile uint32_t sw_depth, sw_maxdepth;
static void rec(uint32_t id) { if (ord_n < 16u) ord[ord_n++] = id; }
void COMP0_IRQHandler(void) { rec(10); sw_depth++; if (sw_depth > sw_maxdepth) sw_maxdepth = sw_depth; if (in_low) { NVIC_SetPendingIRQ(COMP1_INT_IRQn); rec(11); } sw_depth--; rec(12); }
void COMP1_IRQHandler(void) { rec(20); sw_depth++; if (sw_depth > sw_maxdepth) sw_maxdepth = sw_depth; sw_depth--; rec(21); }
static TIM_HandleTypeDef htim6 = { .Instance = TIM6, .Init = { 31999, 0, 9, 0, 0, 0 } };      /* 10 ms: 32000 x 10 counts of 32 MHz / 1000 */
static TIM_HandleTypeDef htim7 = { .Instance = TIM7, .Init = { 31999, 0, 6, 0, 0, 0 } };      /* 7 ms */
static volatile uint32_t spin_us_cycles; static volatile float fpu_sink;
void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *h) {
  if (h == &htim6) {                                           /* the slow one: busy for 3 ms */
    { float t = fpu_sink; for (int k = 0; k < 50; k++) t = t * 1.0001f + 0.5f; fpu_sink = t; }      /* the handler uses the FPU registers */
    lo_runs++; in_low = 1; lo_entry_cyc = DWT->CYCCNT; uint32_t t0 = DWT->CYCCNT; while (DWT->CYCCNT - t0 < spin_us_cycles) { } lo_exit_cyc = DWT->CYCCNT; in_low = 0;
  } else if (h == &htim7) {
    hi_runs++; if (in_low) nested_seen++; hi_entry_cyc = DWT->CYCCNT;
  }
}
/* ---- FPU in an interrupt ---- */
void HAL_TIM_PeriodElapsedCallback_fpu(void) { }
static float fpu_loop(void) { volatile float a = 1.0f; for (int i = 0; i < 300000; i++) { a = a * 1.0000001f + 0.0000001f; } return a; }

int main(void) {
  s_cpuid = SCB->CPUID; s_cpacr = SCB->CPACR; s_fpccr = FPU->FPCCR; s_ccr = SCB->CCR; s_vtor0 = SCB->VTOR; s_aircr0 = SCB->AIRCR; s_shcsr0 = SCB->SHCSR; s_idpfr1 = SCB->ID_PFR[1];
  s_sau_type = *(volatile uint32_t *)0xE000EDD4u; s_sau_ctrl = *(volatile uint32_t *)0xE000EDD0u; s_mpu_type = MPU->TYPE; s_control = __get_CONTROL();
  s_tt_flash = tt((const void *)0x10000000u); s_tt_sram = tt((const void *)0x30000000u); s_tt_per = tt((const void *)0x40000000u); s_tt_sper = tt((const void *)0x50000000u);
  SYSCFG_DL_init(); HAL_Init(); HAL_UART_Init(&huart);
  CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk; DWT->CYCCNT = 0; DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
  snprintf(line, sizeof line, "\r\nBOOT stm32-hal-m33-features SystemCoreClock=%u\r\n", (unsigned)SystemCoreClock); out(line);

  /* F1 TrustZone state: the core is in Secure state if it can read the SAU; the SAU is not set up and no partition file is used */
  int secure = (s_sau_type & 0xFFu) != 0;
  REPORT(1, "trustzone.state_at_reset", 2, "CPUID %08X, ID_PFR1.Security %u, SAU regions %u, SAU CTRL %u (ENABLE %u, ALLNS %u), CONTROL %u; TT of 0x10000000 (flash) %08X, 0x30000000 (SRAM) %08X, 0x40000000 %08X, 0x50000000 %08X; BFHFNMINS %u; %s state",
         (unsigned)s_cpuid, (unsigned)((s_idpfr1 >> 4) & 0xFu), (unsigned)(s_sau_type & 0xFFu), (unsigned)s_sau_ctrl, (unsigned)(s_sau_ctrl & 1u), (unsigned)((s_sau_ctrl >> 1) & 1u), (unsigned)s_control,
         (unsigned)s_tt_flash, (unsigned)s_tt_sram, (unsigned)s_tt_per, (unsigned)s_tt_sper, (unsigned)((s_aircr0 >> 13) & 1u), secure ? "Secure" : "Non-secure");
  /* F2 the reset state an M4 program meets */
  REPORT(2, "core.reset_state", 2, "CPACR %08X (CP10/CP11 %s), FPCCR %08X (ASPEN %u LSPEN %u), CCR %08X (UNALIGN_TRP %u DIV_0_TRP %u), VTOR %08X, AIRCR PRIGROUP %u, SHCSR %08X (MemManage %u BusFault %u UsageFault %u enabled), MPU TYPE.DREGION %u, NVIC priority bits %u",
         (unsigned)s_cpacr, ((s_cpacr >> 20) & 0xFu) == 0xFu ? "full access" : "not enabled", (unsigned)s_fpccr, (unsigned)(s_fpccr >> 31), (unsigned)((s_fpccr >> 30) & 1u), (unsigned)s_ccr, (unsigned)((s_ccr >> 3) & 1u), (unsigned)((s_ccr >> 4) & 1u),
         (unsigned)s_vtor0, (unsigned)((s_aircr0 >> 8) & 7u), (unsigned)s_shcsr0, (unsigned)((s_shcsr0 >> 16) & 1u), (unsigned)((s_shcsr0 >> 17) & 1u), (unsigned)((s_shcsr0 >> 18) & 1u), (unsigned)((s_mpu_type >> 8) & 0xFFu), (unsigned)__NVIC_PRIO_BITS);

  /* F3 priority bits: write all ones to a priority register and read back */
  NVIC_SetPriority(COMP0_INT_IRQn, 0xFFu); uint32_t pb = NVIC->IPR[COMP0_INT_IRQn] & 0xFFu; NVIC->IPR[COMP0_INT_IRQn] = 0;
  REPORT(3, "nvic.implemented_priority_bits", __builtin_popcount(pb) == (int)__NVIC_PRIO_BITS, "IPR reads %02X after writing FF: %d bits, header says %u; ST's HAL_Init group (PRIORITYGROUP_4 = %u) leaves PRIGROUP %u: %u pre-empt levels, %u sub-levels",
         (unsigned)pb, __builtin_popcount(pb), (unsigned)__NVIC_PRIO_BITS, (unsigned)NVIC_PRIORITYGROUP_4, (unsigned)HAL_NVIC_GetPriorityGrouping(), 1u << (7u - HAL_NVIC_GetPriorityGrouping()), 1u << (HAL_NVIC_GetPriorityGrouping() + __NVIC_PRIO_BITS - 7u));

  /* F4 the vector table the SDK ships: entries 4 to 6 are the MemManage, BusFault and UsageFault vectors */
  const uint32_t *vt = (const uint32_t *)s_vtor0;
  REPORT(4, "vectors.sdk_table_fault_slots", 2, "vector table at %08X: reset %08X, NMI %08X, HardFault %08X, MemManage %08X, BusFault %08X, UsageFault %08X, SVC %08X, PendSV %08X, SysTick %08X", (unsigned)s_vtor0, (unsigned)vt[1], (unsigned)vt[2], (unsigned)vt[3], (unsigned)vt[4], (unsigned)vt[5], (unsigned)vt[6], (unsigned)vt[11], (unsigned)vt[14], (unsigned)vt[15]);
  vt_install();
  REPORT(5, "vectors.move_with_scb_vtor", SCB->VTOR == (uint32_t)ram_vt && (uint32_t)ram_vt >= 0x30000000u, "SCB->VTOR now %08X (a 512-byte-aligned table in RAM), MemManage, BusFault and UsageFault enabled", (unsigned)SCB->VTOR);

  /* F6 M4 bit-band aliases: 0x22000000 and 0x42000000 */
  { uint32_t v1, v2, f1 = try_read(0x22000000u, &v1), f2 = try_read(0x42000000u, &v2); uint32_t sram_word = 0; (void)sram_word;
    REPORT(6, "bitband.m4_alias_addresses", 2, "read of 0x22000000 %s (value %08X), read of 0x42000000 %s (value %08X): the M33 has no bit-band; SRAM here starts at 0x30000000 and peripherals at 0x40000000, so ST's BITBAND macros point at other memory", f1 ? "faults" : "returns", (unsigned)v1, f2 ? "faults" : "returns", (unsigned)v2); }

  /* F7 unaligned access */
  { static uint8_t buf[16] __attribute__((aligned(4))); for (int i = 0; i < 16; i++) buf[i] = (uint8_t)(0x10 + i);
    volatile uint32_t *u = (volatile uint32_t *)(buf + 1); uint32_t v = *u; *u = 0xA5A5A5A5u; uint32_t b0 = buf[0], b1 = buf[1], b4 = buf[4], b5 = buf[5];
    REPORT(7, "unaligned.word_load_store", v == 0x14131211u && b0 == 0x10 && b1 == 0xA5 && b4 == 0xA5 && b5 == 0x15, "word load at an odd address %08X (want 14131211), then a word store: bytes %02X %02X %02X %02X; CCR.UNALIGN_TRP is %u (LDRD, LDM and STM still fault when unaligned, as on an M4)", (unsigned)v, (unsigned)b0, (unsigned)b1, (unsigned)b4, (unsigned)b5, (unsigned)((SCB->CCR >> 3) & 1u)); }

  /* F8 MPU through CMSIS: a read-only region over a RAM buffer, and an execute-never region */
  { static uint32_t ro_buf[8] __attribute__((aligned(32))); static uint16_t xn_code[16] __attribute__((aligned(32)));
    for (int i = 0; i < 8; i++) ro_buf[i] = 0x1000u + (uint32_t)i; xn_code[0] = 0x4770; xn_code[1] = 0xBF00;      /* bx lr */
    uint32_t mpu_regions = (MPU->TYPE >> 8) & 0xFFu;
    ARM_MPU_Disable();
    ARM_MPU_SetMemAttr(0, ARM_MPU_ATTR(ARM_MPU_ATTR_MEMORY_(1, 1, 1, 1), ARM_MPU_ATTR_MEMORY_(1, 1, 1, 1)));       /* write-back, read- and write-allocate */
    ARM_MPU_SetRegion(0, ARM_MPU_RBAR((uint32_t)ro_buf, ARM_MPU_SH_NON, 1u, 1u, 1u), ARM_MPU_RLAR((uint32_t)ro_buf + 31u, 0));     /* read-only, any privilege, no execute */
    ARM_MPU_SetRegion(1, ARM_MPU_RBAR((uint32_t)xn_code, ARM_MPU_SH_NON, 0u, 1u, 1u), ARM_MPU_RLAR((uint32_t)xn_code + 31u, 0));   /* read-write, execute never */
    ARM_MPU_Enable(MPU_CTRL_PRIVDEFENA_Msk | MPU_CTRL_HFNMIENA_Msk);
    uint32_t before = flt_mem; skip_mode = 1;
    __asm volatile("movs r3, #99\n str r3, [%0]" :: "l"(&ro_buf[2]) : "r3", "memory"); __DSB(); __ISB(); skip_mode = 0;
    uint32_t wfault = flt_mem - before, mmfsr = flt_cfsr & 0xFFu, mmfar = flt_mmfar; uint32_t rd = ro_buf[3], unchanged = ro_buf[2];
    REPORT(8, "mpu.read_only_region_faults_on_store", mpu_regions >= 2 && wfault == 1 && (mmfsr & 0x02u) && unchanged == 0x1002u && rd == 0x1003u && (mmfar == (uint32_t)&ro_buf[2]), "%u regions; a store to the read-only buffer gave %u MemManage fault (MMFSR %02X, DACCVIOL %u, MMFAR %08X, address %08X), the word kept %04X, a read gave %04X",
           (unsigned)mpu_regions, (unsigned)wfault, (unsigned)mmfsr, (unsigned)((mmfsr >> 1) & 1u), (unsigned)mmfar, (unsigned)(uint32_t)&ro_buf[2], (unsigned)unchanged, (unsigned)rd);
    before = flt_mem; skip_mode = 2; void (*fn)(void) = (void (*)(void))((uint32_t)xn_code | 1u); fn(); skip_mode = 0;
    uint32_t xfault = flt_mem - before, xmmfsr = flt_cfsr & 0xFFu;
    REPORT(9, "mpu.execute_never_region_faults_on_fetch", xfault == 1 && (xmmfsr & 0x01u), "calling code in the execute-never region gave %u MemManage fault (MMFSR %02X, IACCVIOL %u)", (unsigned)xfault, (unsigned)xmmfsr, (unsigned)(xmmfsr & 1u));
    ARM_MPU_SetRegion(1, ARM_MPU_RBAR((uint32_t)xn_code, ARM_MPU_SH_NON, 0u, 1u, 0u), ARM_MPU_RLAR((uint32_t)xn_code + 31u, 0));   /* the same region with execute allowed */
    before = flt_mem; skip_mode = 2; fn(); skip_mode = 0;
    REPORT(10, "mpu.execute_allowed_after_region_change", flt_mem == before, "the same call with XN cleared gave %u new MemManage faults", (unsigned)(flt_mem - before));
    ARM_MPU_Disable();
  }

  /* F11 FPU: a float loop with and without a timer interrupt that also uses the FPU (lazy stacking keeps the registers) */
  { float ref = fpu_loop(); spin_us_cycles = 0;
    HAL_TIM_Base_Init(&htim6); htim6.Init.Period = 9; HAL_NVIC_SetPriority(TIM6_IRQn, 5, 0); HAL_TIM_Base_Start_IT(&htim6);
    float with = fpu_loop(); HAL_TIM_Base_Stop_IT(&htim6);
    REPORT(11, "fpu.context_kept_across_interrupts", ref == with, "300000 float steps: %08X without interrupts, %08X with a 10 ms timer interrupt running (lo_runs %u); FPCCR %08X (ASPEN %u LSPEN %u)", (unsigned)*(uint32_t *)&ref, (unsigned)*(uint32_t *)&with, (unsigned)lo_runs, (unsigned)FPU->FPCCR, (unsigned)(FPU->FPCCR >> 31), (unsigned)((FPU->FPCCR >> 30) & 1u)); }

  /* F12 nested interrupts, software-triggered: ST's HAL_NVIC_SetPriorityGrouping and HAL_NVIC_SetPriority on two interrupts */
  { HAL_NVIC_SetPriorityGrouping(NVIC_PRIORITYGROUP_4); HAL_NVIC_SetPriority(COMP0_INT_IRQn, 8, 0); HAL_NVIC_SetPriority(COMP1_INT_IRQn, 2, 0); HAL_NVIC_EnableIRQ(COMP0_INT_IRQn); HAL_NVIC_EnableIRQ(COMP1_INT_IRQn);
    ord_n = 0; sw_maxdepth = 0; in_low = 1; NVIC_SetPendingIRQ(COMP0_INT_IRQn); __DSB(); __ISB(); in_low = 0;
    int nested = ord_n >= 5 && ord[0] == 10 && ord[1] == 20 && ord[2] == 21 && ord[3] == 11 && ord[4] == 12;   /* the pend takes effect before the next instruction of the low handler, so 20 and 21 come before 11 */
    REPORT(12, "nvic.preemption_high_over_low", nested && sw_maxdepth == 2, "low (pre-empt 8) pends high (pre-empt 2) from inside its handler: order %u %u %u %u %u, depth %u (nested: 10 20 21 11 12)", (unsigned)ord[0], (unsigned)ord[1], (unsigned)ord[2], (unsigned)ord[3], (unsigned)ord[4], (unsigned)sw_maxdepth);
    HAL_NVIC_SetPriority(COMP0_INT_IRQn, 2, 0); HAL_NVIC_SetPriority(COMP1_INT_IRQn, 8, 0);
    ord_n = 0; sw_maxdepth = 0; in_low = 1; NVIC_SetPendingIRQ(COMP0_INT_IRQn); __DSB(); __ISB(); in_low = 0;
    int deferred = ord_n >= 5 && ord[0] == 10 && ord[1] == 11 && ord[2] == 12 && ord[3] == 20 && ord[4] == 21;
    REPORT(13, "nvic.lower_priority_waits", deferred && sw_maxdepth == 1, "high (pre-empt 2) pends low (pre-empt 8): order %u %u %u %u %u, depth %u (deferred: 10 11 12 20 21)", (unsigned)ord[0], (unsigned)ord[1], (unsigned)ord[2], (unsigned)ord[3], (unsigned)ord[4], (unsigned)sw_maxdepth);
    /* sub-priority: same pre-empt level, different sub-level, both pending with interrupts masked: the lower sub-level runs first and neither pre-empts */
    HAL_NVIC_SetPriority(COMP0_INT_IRQn, 4, 3); HAL_NVIC_SetPriority(COMP1_INT_IRQn, 4, 1);
    ord_n = 0; sw_maxdepth = 0; in_low = 0; __disable_irq(); NVIC_SetPendingIRQ(COMP0_INT_IRQn); NVIC_SetPendingIRQ(COMP1_INT_IRQn); __enable_irq(); __DSB(); __ISB();
    int subord = ord_n >= 4 && ord[0] == 20 && ord[1] == 21 && ord[2] == 10 && ord[3] == 12;
    REPORT(14, "nvic.sub_priority_orders_but_does_not_preempt", subord && sw_maxdepth == 1, "same pre-empt level 4, sub 3 and sub 1 pending together: order %u %u %u %u (sub 1 first: 20 21 10 12), depth %u", (unsigned)ord[0], (unsigned)ord[1], (unsigned)ord[2], (unsigned)ord[3], (unsigned)sw_maxdepth);
    HAL_NVIC_DisableIRQ(COMP0_INT_IRQn); HAL_NVIC_DisableIRQ(COMP1_INT_IRQn);
  }

  /* F15 nested interrupts from two real timers: TIM6 (TIMG8_0, 10 ms, busy 3 ms in its handler) and TIM7 (TIMG8_1, 7 ms, short handler), measured over 1 s each way */
  { spin_us_cycles = 3u * (SystemCoreClock / 1000u);
    HAL_NVIC_SetPriority(TIM6_IRQn, 8, 0); HAL_NVIC_SetPriority(TIM7_IRQn, 2, 0);
    lo_runs = hi_runs = nested_seen = 0; HAL_TIM_Base_Init(&htim6); HAL_TIM_Base_Init(&htim7); HAL_TIM_Base_Start_IT(&htim6); HAL_TIM_Base_Start_IT(&htim7); HAL_Delay(1000); HAL_TIM_Base_Stop_IT(&htim6); HAL_TIM_Base_Stop_IT(&htim7);
    uint32_t a_lo = lo_runs, a_hi = hi_runs, a_nest = nested_seen;
    HAL_NVIC_SetPriority(TIM6_IRQn, 2, 0); HAL_NVIC_SetPriority(TIM7_IRQn, 8, 0);
    lo_runs = hi_runs = nested_seen = 0; HAL_TIM_Base_Start_IT(&htim6); HAL_TIM_Base_Start_IT(&htim7); HAL_Delay(1000); HAL_TIM_Base_Stop_IT(&htim6); HAL_TIM_Base_Stop_IT(&htim7);
    uint32_t b_lo = lo_runs, b_hi = hi_runs, b_nest = nested_seen;
    REPORT(15, "nvic.two_timers_preemption_measured", a_nest > 0 && b_nest == 0 && a_hi >= 140 && b_hi >= 90, "TIM7 higher priority: TIM6 handler ran %u times, TIM7 handler %u times, %u of them inside a TIM6 handler (3 ms busy each); TIM6 higher priority: %u and %u runs, %u inside a TIM6 handler", (unsigned)a_lo, (unsigned)a_hi, (unsigned)a_nest, (unsigned)b_lo, (unsigned)b_hi, (unsigned)b_nest);
  }

  /* F16 HAL_MPU_ConfigRegion with a size outside ST's 32 bytes (4) to 4 GB (31): refused, nothing written (Codex finding 19: the shift of 1 by Size + 1 was undefined for Size of 31 and more) */
  { static uint8_t blk[64] __attribute__((aligned(32))); MPU_Region_InitTypeDef r = { 1, 6, (uint32_t)blk, 0, 0, 0, 3, 1, 0, 1, 0 }; uint32_t rl[5], i = 0;
    ARM_MPU_Disable();
    static const uint8_t sizes[4] = { 32, 40, 3, 255 };
    for (; i < 4; i++) { ARM_MPU_ClrRegion(6); r.Size = sizes[i]; HAL_MPU_ConfigRegion(&r); MPU->RNR = 6; rl[i] = MPU->RLAR; }
    ARM_MPU_ClrRegion(6); r.Size = 4; HAL_MPU_ConfigRegion(&r); MPU->RNR = 6; rl[4] = MPU->RLAR; uint32_t rbar = MPU->RBAR;
    ARM_MPU_ClrRegion(6); r.Size = 5; r.BaseAddress = 0xFFFFFFC0u; HAL_MPU_ConfigRegion(&r); MPU->RNR = 6; uint32_t top = MPU->RLAR;                 /* 128 bytes from 0xFFFFFFC0 runs past the top: limit stops at 0xFFFFFFFF */
    ARM_MPU_ClrRegion(6);
    REPORT(16, "mpu.config_region_size_range", !(rl[0] & 1u) && !(rl[1] & 1u) && !(rl[2] & 1u) && !(rl[3] & 1u) && (rl[4] & 1u) && (rl[4] & ~31u) == (((uint32_t)blk + 31u) & ~31u) && (rbar & ~31u) == (uint32_t)blk && (top & 1u) && (top & ~31u) == 0xFFFFFFE0u,
           "RLAR after Size 32, 40, 3, 255 (all refused: enable bit 0): %08X %08X %08X %08X; Size 4 at %08X: RLAR %08X (limit %08X); Size 5 at 0xFFFFFFC0: RLAR %08X (limit stops at the top)", (unsigned)rl[0], (unsigned)rl[1], (unsigned)rl[2], (unsigned)rl[3], (unsigned)(uint32_t)blk, (unsigned)rl[4], (unsigned)((uint32_t)blk + 31u), (unsigned)top);
  }
  /* F17 the boot jump API on this chip (Codex finding 4): fr_app_valid with the bounds of 1 MB flash at 0x10000000 and 256 kB SRAM at 0x30000000 (the Secure alias this image links to). The table of this image must be valid; tables in RAM
     are refused (their reset vector is not above their own address in flash); no jump is made. */
  { static uint32_t t_sp_hi[2], t_sp_lo[2], t_pc_even[2], t_pc_hi[2], t_pc_ram[2];
    t_sp_hi[0] = 0x30040100u; t_sp_hi[1] = 0x10000101u; t_sp_lo[0] = 0x30000000u; t_sp_lo[1] = 0x10000101u;
    t_pc_even[0] = 0x30010000u; t_pc_even[1] = 0x10000100u; t_pc_hi[0] = 0x30010000u; t_pc_hi[1] = 0x10100001u; t_pc_ram[0] = 0x30010000u; t_pc_ram[1] = 0x30000001u;
    int b = fr_app_valid((uint32_t)t_sp_hi), c = fr_app_valid((uint32_t)t_sp_lo), d = fr_app_valid((uint32_t)t_pc_even), e = fr_app_valid((uint32_t)t_pc_hi), f = fr_app_valid((uint32_t)t_pc_ram);
    int g = fr_app_valid(0x10000000u), sp0 = (int)(*(volatile uint32_t *)0x10000000u >> 16);                      /* this image's own vector table at the start of flash */
    REPORT(17, "boot.fr_app_valid_bounds", g == 1 && !b && !c && !d && !e && !f, "this image's table at 0x10000000 (stack %04Xxxxx) %d (want 1); RAM tables with stack above 256 kB SRAM %d, stack in the first 256 bytes %d, even reset vector %d, reset vector past 1 MB flash %d, reset vector in RAM %d (all must be 0)", sp0, g, b, c, d, e, f);
  }
  out("DONE\r\n"); fr_done = 0xD0D0D0D0u;
  for (;;) { HAL_Delay(500); }
}
