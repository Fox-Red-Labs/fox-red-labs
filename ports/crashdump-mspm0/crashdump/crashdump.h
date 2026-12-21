/* SPDX-License-Identifier: BSD-3-Clause */
/* crashdump: save what a Cortex-M0+ (ARMv6-M) or Cortex-M33 (ARMv8-M Mainline) was doing when it faulted, survive the reset, hand the record to the application.
 *
 * Written fresh for this repository; no code taken from another crash-dump project.
 * No board code in here: the board's start-up passes in the RAM limits, the stack limit and the reset cause.
 *
 * Flow:
 *   fault (HardFault or NMI) -> naked entry switches MSP to a private crash stack -> crashdump_capture() fills one record in
 *   .noinit RAM, seals it with a CRC-32 -> optional hook stores it in flash -> system reset (SYSRESETREQ).
 *   next boot: crashdump_init() -> crashdump_pending() -> crashdump_read() -> crashdump_to_hex() -> crashdump_clear().
 *
 * Record: an array of 32-bit words, layout version 2. Word indexes are CD_W_*; the host decoder reads the same layout.
 * Everything is little endian words; the hex line prints each word as 8 hex digits, first word first.
 */
#ifndef CRASHDUMP_H
#define CRASHDUMP_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ---- build-time settings (define on the compiler command line to change) ---- */
#ifndef CRASHDUMP_STACK_WORDS
#define CRASHDUMP_STACK_WORDS 32u       /* words of the faulting stack copied into the record, from the stack pointer upward */
#endif
#ifndef CRASHDUMP_CRASH_STACK_BYTES
#define CRASHDUMP_CRASH_STACK_BYTES 256 /* the private stack the handler runs on; the capture path needs well under this */
#endif
#ifndef CRASHDUMP_ENABLE_FLASH
#define CRASHDUMP_ENABLE_FLASH 0        /* 1: also call crashdump_flash_store_hook() before the reset (see README, off by default) */
#endif
#ifndef CRASHDUMP_NMI
#define CRASHDUMP_NMI 1                 /* 1: NMI_Handler is the kit's too */
#endif

#define CRASHDUMP_MAGIC   0x43525348u   /* "CRSH" */
/* 1: the Cortex-M33 record and entry, with the fault status registers, the stack limits and the long FPU frame. Chosen from the compiler's target. */
#ifndef CRASHDUMP_V8M
#if defined(__ARM_ARCH_8M_MAIN__) || defined(__ARM_ARCH_8_1M_MAIN__)
#define CRASHDUMP_V8M 1
#else
#define CRASHDUMP_V8M 0
#endif
#endif

#if CRASHDUMP_V8M
#define CRASHDUMP_VERSION 3u   /* 3: version 2 plus six words before the stack words */
#else
#define CRASHDUMP_VERSION 2u
#endif
/* 2: word CD_W_BUILD_ID is crashdump_build_id, which the decoder compares with the ELF's symbol (BUILD-ID.md) */

/* Word indexes of the record. */
enum {
    CD_W_MAGIC = 0,
    CD_W_VERSION_LEN,   /* (version << 16) | total words including the CRC word */
    CD_W_BUILD_ID,      /* the link's crashdump_build_id, as passed to crashdump_init; the decoder refuses an ELF whose symbol differs */
    CD_W_KIND,          /* CD_KIND_* */
    CD_W_BOOT_CAUSE,    /* hardware reset cause of the boot during which the fault happened (as passed to crashdump_init) */
    CD_W_FLAGS,         /* CD_F_* */
    CD_W_MSP,           /* main stack pointer when the fault was taken (after the hardware pushed the frame, if it did) */
    CD_W_PSP,           /* process stack pointer */
    CD_W_R0, CD_W_R1, CD_W_R2, CD_W_R3, CD_W_R12, CD_W_LR, CD_W_PC, CD_W_XPSR,   /* the hardware-stacked frame */
    CD_W_R4, CD_W_R5, CD_W_R6, CD_W_R7, CD_W_R8, CD_W_R9, CD_W_R10, CD_W_R11,    /* registers the frame does not hold */
    CD_W_EXC_RETURN,    /* LR on handler entry: 0xFFFFFFF9 (thread, MSP) or 0xFFFFFFFD (thread, PSP) */
    CD_W_HANDLER_CYC,   /* cycles from handler entry to just before the record is built (the CRC is not included; 0 when no cycle counter).
                         * The larger number that includes building the record and the CRC is crashdump_total_cycles(), kept outside the record. */
    CD_W_FAULT_SP,      /* the stack pointer of the faulting code: frame address plus the frame size (and the alignment pad) */
    CD_W_NSTACK,        /* number of stack words that follow (0 when the stack pointer was not inside RAM) */
#if CRASHDUMP_V8M
    CD_W_CFSR,          /* which fault it was: MemManage, BusFault and UsageFault status bits */
    CD_W_HFSR,          /* HardFault status; bit 30 (FORCED) means CFSR has the reason */
    CD_W_MMFAR,         /* the address a MemManage fault was about; valid when CFSR bit 7 is set */
    CD_W_BFAR,          /* the address a BusFault was about; valid when CFSR bit 15 is set */
    CD_W_MSPLIM,        /* the main and process stack limits at the fault */
    CD_W_PSPLIM,
#endif
    CD_W_STACK0         /* first of CRASHDUMP_STACK_WORDS stack words, then the CRC word */
};
#define CRASHDUMP_RECORD_WORDS (CD_W_STACK0 + CRASHDUMP_STACK_WORDS + 1u)

enum { CD_KIND_HARDFAULT = 1, CD_KIND_NMI = 2, CD_KIND_SOFT = 3 };

/* CD_W_FLAGS bits */
#define CD_F_FRAME_OK   (1u << 0)   /* the stacked frame was inside RAM and was read */
#define CD_F_USED_PSP   (1u << 1)   /* the faulting code was on the process stack */
#define CD_F_STACK_OK   (1u << 2)   /* the stack words were copied */
#define CD_F_SP_BELOW   (1u << 3)   /* the faulting stack pointer was below the registered stack limit: stack overflow */
#define CD_F_SP_OUTSIDE (1u << 4)   /* the faulting stack pointer was outside RAM altogether: the stack is gone */
#define CD_F_TRUNCATED  (1u << 5)   /* fewer than CRASHDUMP_STACK_WORDS words were available before the end of RAM */
#define CD_F_FP_FRAME   (1u << 7)   /* Cortex-M33: the frame was the 104-byte one with the FPU registers */
#define CD_F_NOT_PUSHED (1u << 8)   /* Cortex-M33: the hardware could not push the frame (stack limit or stacking error): pc, lr and r0 to r3 are lost */
#define CD_F_NO_BOUNDS  (1u << 6)   /* the fault came before crashdump_init: RAM bounds unknown, no frame or stack was read */

/* ---- application interface ---- */

/* 32-bit id of this link, a const in flash. The build script generates it per link (board/gen_build_id.py: a hash of the object files and
 * the linker file) and links it as its own object. Pass it to crashdump_init(); the decoder reads the same symbol from the ELF. */
extern const uint32_t crashdump_build_id;

/* Call once, first thing after the clock is up. ram_lo/ram_hi: the RAM range the stack may live in (for bounds checks);
 * stack_lo: the lowest address the stack should reach (the linker's stack base; pass 0 when unknown);
 * build_id: pass crashdump_build_id; boot_cause: the hardware reset cause of this boot (read it once, the MSPM0
 * register clears when read). Validates the stored record (magic, length, CRC) and drops it if it is damaged. */
void crashdump_init(uint32_t ram_lo, uint32_t ram_hi, uint32_t stack_lo, uint32_t build_id, uint32_t boot_cause);

struct crashdump_in;
uint32_t crashdump_total_cycles(void);                        /* cycles from handler entry to the reset request, CRC included, kept beside the record (not in the CRC): the `CYC` number */
uint32_t crashdump_dropped(void);                             /* faults that came while an unread record was waiting (the first record is kept, later ones are only counted) */
int crashdump_bounds_ok(void);                                /* 1 once crashdump_init has set the RAM bounds (they live in .noinit, garbage after a cold start) */
int crashdump_in_ram(uint32_t a, uint32_t bytes);             /* 1 when [a, a+bytes) is inside the registered RAM; 0 before crashdump_init */
int crashdump_store(const struct crashdump_in *in, uint32_t build_id, uint32_t boot_cause); /* the handler's store step: keeps the first record; 1 = stored */
int crashdump_pending(void);                                  /* 1 when a valid record from before the last reset is waiting */
const uint32_t *crashdump_read(uint32_t *nwords);             /* the record, or NULL; nwords is the word count including the CRC */
void crashdump_clear(void);                                   /* forget the record (zeroes the magic) */
uint32_t crashdump_crc32(const uint32_t *w, uint32_t nwords); /* CRC-32 (IEEE 802.3, as zlib) over nwords little-endian words */

/* Writes "CD1:" and the record as hex, one line, no newline, using the application's character sink. Returns characters written. */
uint32_t crashdump_to_hex(void (*putc_fn)(char), const uint32_t *rec, uint32_t nwords);

/* Take a fault on purpose from the application (assert hooks): captures and resets exactly like a hardware fault. Does not return. */
void crashdump_soft_fault(void) __attribute__((noreturn));

/* ---- optional hooks the board may provide ---- */

/* Cycle counter for CD_W_HANDLER_CYC. The default reads the SysTick current value (24-bit, counts down at the core clock) and
 * reports 0 when SysTick is not running. Define CRASHDUMP_CYCLES_FN(x) to use another source. */
#ifndef CRASHDUMP_CYCLES_FN
#define CRASHDUMP_CYCLES_FN() (*(volatile uint32_t *) 0xE000E018u)
#endif

#if CRASHDUMP_ENABLE_FLASH
/* Board provides this: store nwords words at a flash sector reserved for crash records. Runs inside the fault handler, on the crash
 * stack, before the reset. It must not use the faulting stack or interrupts. Return 0 on success. */
int crashdump_flash_store_hook(const uint32_t *rec, uint32_t nwords);
#endif

/* ---- seam for the host test and the M33 version: build a record without the hardware ---- */
struct crashdump_in {
    uint32_t kind, flags_extra, msp, psp, exc_return, cycles;
    const uint32_t *frame;      /* eight stacked words r0 r1 r2 r3 r12 lr pc xpsr, or NULL when the frame was unreadable */
    const uint32_t *r4_r11;     /* eight words */
    const uint32_t *stack;      /* up to CRASHDUMP_STACK_WORDS words from fault_sp upward, or NULL */
    uint32_t fault_sp, nstack;
#if CRASHDUMP_V8M
    uint32_t status[6];         /* CFSR, HFSR, MMFAR, BFAR, MSPLIM, PSPLIM */
#endif
};
void crashdump_build(uint32_t *rec, const struct crashdump_in *in, uint32_t build_id, uint32_t boot_cause);

#ifdef __cplusplus
}
#endif
#endif
