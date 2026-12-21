/* SPDX-License-Identifier: BSD-3-Clause */
/* crashdump for Cortex-M0+ (ARMv6-M) and Cortex-M33 (ARMv8-M Mainline, CRASHDUMP_V8M). See crashdump.h for the flow and the record layout. Written fresh for this repository. */
#include "crashdump.h"

#ifndef CRASHDUMP_NOINIT
#ifdef CRASHDUMP_HOST_TEST
#define CRASHDUMP_NOINIT
#elif defined(__ti__) || defined(__TI_ARM__)
#define CRASHDUMP_NOINIT __attribute__((section(".TI.noinit")))
#else
#define CRASHDUMP_NOINIT __attribute__((section(".noinit")))
#endif
#endif

#define CD_STR2(x) #x
#define CD_STR(x) CD_STR2(x)
#define CD_STACK_ALIGN __attribute__((aligned(8)))

/* All the kit's RAM is ONE block in the .noinit section, so a linker file can put it in one place (README, "Linker lines").
 * Order matters: the crash stack is the lowest member, so running off its end hits nothing the kit needs; everything else is
 * set again by crashdump_init() on every boot, except rec and total_cycles, which are what survives the reset. */
struct crashdump_state_s {
    uint32_t crash_stack[CRASHDUMP_CRASH_STACK_BYTES / 4u];   /* the handler's private stack (must stay the first member) */
#if CRASHDUMP_V8M
    uint32_t entry_regs[13];       /* as below, then [11] MSPLIM, [12] PSPLIM */
#else
    uint32_t entry_regs[11];       /* [0..7] r4..r11, [8] kind, [9] SysTick value at entry, [10] EXC_RETURN: filled by the assembly entry */
#endif
    uint32_t soft_marker;
    uint32_t ram_lo, ram_hi, stack_lo, build_id, boot_cause;
    uint32_t total_cycles;         /* beside the record, not in the CRC: cycles from handler entry to the reset request, CRC included */
    uint32_t bounds_chk;           /* check word over the three bounds below: tells crashdump_init has run */
    uint32_t dropped;              /* faults that came while an unread record was waiting; the first record is kept */
    uint32_t rec[CRASHDUMP_RECORD_WORDS];
} CD_STACK_ALIGN;
struct crashdump_state_s crashdump_state CRASHDUMP_NOINIT;
#define g_rec          crashdump_state.rec
#define g_ram_lo       crashdump_state.ram_lo
#define g_ram_hi       crashdump_state.ram_hi
#define g_stack_lo     crashdump_state.stack_lo
#define g_build_id     crashdump_state.build_id
#define g_boot_cause   crashdump_state.boot_cause
#define g_total_cycles crashdump_state.total_cycles
#define g_bounds_chk   crashdump_state.bounds_chk
#define g_dropped      crashdump_state.dropped
#define CD_BOUNDS_KEY  0x5A17C0DEu
static uint32_t g_pending;      /* ordinary RAM: zero at start-up, set by crashdump_init */

uint32_t crashdump_total_cycles(void) { return g_total_cycles; }
uint32_t crashdump_dropped(void) { return g_dropped; }

/* The RAM bounds live in the .noinit block, so after a cold power-up they are garbage until crashdump_init runs. A check word over them
 * (a fault before init sees a wrong check word with probability 1 - 2^-32) keeps the handler from reading through a garbage pointer. */
static uint32_t bounds_chk_of(void) { return g_ram_lo ^ (g_ram_hi * 3u) ^ (g_stack_lo * 5u) ^ CD_BOUNDS_KEY; }
int crashdump_bounds_ok(void) { return g_bounds_chk == bounds_chk_of(); }
/* 1 when [a, a+bytes) lies inside the registered RAM range; 0 also when crashdump_init has not run (bounds unknown). */
int crashdump_in_ram(uint32_t a, uint32_t bytes)
{
    return crashdump_bounds_ok() && a >= g_ram_lo && a <= g_ram_hi && bytes <= g_ram_hi - a;
}

/* CRC-32, polynomial 0xEDB88320 reflected, init and final xor 0xFFFFFFFF: the same value as zlib.crc32 over the little-endian bytes.
 * Nibble table: 64 bytes of flash, 8 steps a word. */
uint32_t crashdump_crc32(const uint32_t *w, uint32_t nwords)
{
    static const uint32_t t[16] = {
        0x00000000u, 0x1DB71064u, 0x3B6E20C8u, 0x26D930ACu, 0x76DC4190u, 0x6B6B51F4u, 0x4DB26158u, 0x5005713Cu,
        0xEDB88320u, 0xF00F9344u, 0xD6D6A3E8u, 0xCB61B38Cu, 0x9B64C2B0u, 0x86D3D2D4u, 0xA00AE278u, 0xBDBDF21Cu};
    uint32_t c = 0xFFFFFFFFu;
    for (uint32_t i = 0; i < nwords; i++) {
        uint32_t v = ((const volatile uint32_t *) w)[i];
        for (uint32_t k = 0; k < 8; k++) {      /* little endian: low byte first, low nibble first */
            c = t[(c ^ v) & 0xFu] ^ (c >> 4);
            v >>= 4;
        }
    }
    return ~c;
}

static int rec_valid(const uint32_t *r)
{
    const volatile uint32_t *v = (const volatile uint32_t *) r;
    if (v[CD_W_MAGIC] != CRASHDUMP_MAGIC) return 0;
    if (v[CD_W_VERSION_LEN] != ((CRASHDUMP_VERSION << 16) | CRASHDUMP_RECORD_WORDS)) return 0;
    return crashdump_crc32(r, CRASHDUMP_RECORD_WORDS - 1u) == v[CRASHDUMP_RECORD_WORDS - 1u];
}

void crashdump_init(uint32_t ram_lo, uint32_t ram_hi, uint32_t stack_lo, uint32_t build_id, uint32_t boot_cause)
{
    g_ram_lo = ram_lo; g_ram_hi = ram_hi; g_stack_lo = stack_lo; g_build_id = build_id; g_boot_cause = boot_cause;
    g_bounds_chk = bounds_chk_of();
    g_pending = rec_valid(g_rec);
    if (!g_pending) { ((volatile uint32_t *) g_rec)[CD_W_MAGIC] = 0; g_dropped = 0; }   /* damaged or never written: do not keep stale bytes that look half valid */
}

int crashdump_pending(void) { return (int) g_pending; }

const uint32_t *crashdump_read(uint32_t *nwords)
{
    if (!g_pending) return 0;
    if (nwords) *nwords = CRASHDUMP_RECORD_WORDS;
    return g_rec;
}

void crashdump_clear(void)
{
    ((volatile uint32_t *) g_rec)[CD_W_MAGIC] = 0;
    g_dropped = 0;
    g_pending = 0;
}

uint32_t crashdump_to_hex(void (*putc_fn)(char), const uint32_t *rec, uint32_t nwords)
{
    static const char hx[] = "0123456789abcdef";
    uint32_t n = 0;
    putc_fn('C'); putc_fn('D'); putc_fn('1'); putc_fn(':'); n += 4;
    for (uint32_t i = 0; i < nwords; i++)
        for (int s = 28; s >= 0; s -= 4) { putc_fn(hx[(rec[i] >> s) & 0xFu]); n++; }
    return n;
}

/* Fill and seal a record. The host test calls this directly. */
void crashdump_build(uint32_t *rec, const struct crashdump_in *in, uint32_t build_id, uint32_t boot_cause)
{
    volatile uint32_t *r = (volatile uint32_t *) rec;
    for (uint32_t i = 0; i < CRASHDUMP_RECORD_WORDS; i++) r[i] = 0;
    uint32_t flags = in->flags_extra;
    r[CD_W_VERSION_LEN] = (CRASHDUMP_VERSION << 16) | CRASHDUMP_RECORD_WORDS;
    r[CD_W_BUILD_ID] = build_id;
    r[CD_W_KIND] = in->kind;
    r[CD_W_BOOT_CAUSE] = boot_cause;
    r[CD_W_MSP] = in->msp;
    r[CD_W_PSP] = in->psp;
    if (in->frame) {
        for (uint32_t i = 0; i < 8; i++) r[CD_W_R0 + i] = in->frame[i];
        flags |= CD_F_FRAME_OK;
    }
    if (in->r4_r11) for (uint32_t i = 0; i < 8; i++) r[CD_W_R4 + i] = in->r4_r11[i];
    r[CD_W_EXC_RETURN] = in->exc_return;
    r[CD_W_HANDLER_CYC] = in->cycles;
    r[CD_W_FAULT_SP] = in->fault_sp;
#if CRASHDUMP_V8M
    for (uint32_t i = 0; i < 6; i++) r[CD_W_CFSR + i] = in->status[i];
#endif
    if (in->stack && in->nstack) {
        uint32_t n = in->nstack > CRASHDUMP_STACK_WORDS ? CRASHDUMP_STACK_WORDS : in->nstack;
        for (uint32_t i = 0; i < n; i++) r[CD_W_STACK0 + i] = in->stack[i];
        r[CD_W_NSTACK] = n;
        flags |= CD_F_STACK_OK;
        if (n < CRASHDUMP_STACK_WORDS) flags |= CD_F_TRUNCATED;
    }
    r[CD_W_FLAGS] = flags;
    r[CD_W_MAGIC] = CRASHDUMP_MAGIC;
    r[CRASHDUMP_RECORD_WORDS - 1u] = crashdump_crc32(rec, CRASHDUMP_RECORD_WORDS - 1u);
}

/* What the fault handler calls: keep the FIRST record. A record whose magic is set is still unread (clear zeroes it), so a later fault
 * does not overwrite it; it only counts in `dropped`. Returns 1 when the record was stored. */
int crashdump_store(const struct crashdump_in *in, uint32_t build_id, uint32_t boot_cause)
{
    if (((volatile uint32_t *) g_rec)[CD_W_MAGIC] == CRASHDUMP_MAGIC) { g_dropped++; return 0; }
    crashdump_build(g_rec, in, build_id, boot_cause);
    return 1;
}

#if defined(__arm__) && !defined(CRASHDUMP_HOST_TEST)

#define SCS_AIRCR      (*(volatile uint32_t *) 0xE000ED0Cu)
#define SYST_CSR       (*(volatile uint32_t *) 0xE000E010u)
#define SYST_RVR       (*(volatile uint32_t *) 0xE000E014u)

#define crashdump_entry_regs crashdump_state.entry_regs
#define crashdump_soft_marker (*(volatile uint32_t *) &crashdump_state.soft_marker)

static uint32_t cyc_since(uint32_t t0)
{
    if (!(SYST_CSR & 1u)) return 0;
    uint32_t t1 = CRASHDUMP_CYCLES_FN();
    return t0 >= t1 ? t0 - t1 : t0 + SYST_RVR + 1u - t1;
}

#define in_ram crashdump_in_ram

#if CRASHDUMP_V8M
#define SCS_CFSR       (*(volatile uint32_t *) 0xE000ED28u)
#define SCS_HFSR       (*(volatile uint32_t *) 0xE000ED2Cu)
#define SCS_MMFAR      (*(volatile uint32_t *) 0xE000ED34u)
#define SCS_BFAR       (*(volatile uint32_t *) 0xE000ED38u)
#define CD_ON_FLOOR_STACK (!(exc & 4u))                               /* the floor given to crashdump_init is the main stack's */
#define CFSR_STKOF      (1u << 20)                                     /* the stack pointer went below its limit register */
#define CFSR_STACKING   ((1u << 12) | (1u << 4))                       /* STKERR, MSTKERR: an error while the frame was being pushed */
#else
#define CD_ON_FLOOR_STACK 1     /* known limit: a process stack that lies below the main stack's floor is flagged SP_BELOW too */
#endif

/* Point the record at the stack words from sp up to the end of RAM. */
static inline __attribute__((always_inline)) void copy_stack(struct crashdump_in *in, uint32_t sp)
{
    in->fault_sp = sp;
    if (sp >= g_ram_lo && sp < g_ram_hi) {
        uint32_t avail = (g_ram_hi - sp) / 4u;
        in->nstack = avail < CRASHDUMP_STACK_WORDS ? avail : CRASHDUMP_STACK_WORDS;
        in->stack = (const uint32_t *) sp;
    }
}

/* Called by the assembly entry, already on the crash stack. msp and psp are as at entry; frame is the stack pointer the faulting code used. */
void crashdump_capture(uint32_t msp, uint32_t psp, uint32_t frame_addr) __attribute__((noreturn, used));
void crashdump_capture(uint32_t msp, uint32_t psp, uint32_t frame_addr)
{
    uint32_t kind = crashdump_entry_regs[8], t0 = crashdump_entry_regs[9], exc = crashdump_entry_regs[10];
    struct crashdump_in in;
    uint32_t fr[8], flags = 0;
    in.kind = kind;
    if (crashdump_soft_marker == 0x50F7u && kind == CD_KIND_HARDFAULT) in.kind = CD_KIND_SOFT;
    crashdump_soft_marker = 0;
    in.msp = msp; in.psp = psp; in.exc_return = exc; in.cycles = 0;
    in.frame = 0; in.stack = 0; in.nstack = 0; in.fault_sp = frame_addr;
    in.r4_r11 = crashdump_entry_regs;
    if (exc & 4u) flags |= CD_F_USED_PSP;
    if (!crashdump_bounds_ok()) flags |= CD_F_NO_BOUNDS;                    /* fault before crashdump_init: no frame or stack is read */
    else if (!in_ram(frame_addr, 4u)) flags |= CD_F_SP_OUTSIDE;             /* the stack pointer itself points outside RAM */
    else if (CD_ON_FLOOR_STACK && g_stack_lo && frame_addr < g_stack_lo) flags |= CD_F_SP_BELOW; /* inside RAM but under the stack's floor: overflow */
#if CRASHDUMP_V8M
    uint32_t cfsr = SCS_CFSR, frame_bytes = 32u;
    in.status[0] = cfsr; in.status[1] = SCS_HFSR; in.status[2] = SCS_MMFAR; in.status[3] = SCS_BFAR;
    in.status[4] = crashdump_entry_regs[11]; in.status[5] = crashdump_entry_regs[12];
    if (!(exc & 0x10u)) { frame_bytes = 104u; flags |= CD_F_FP_FRAME; }      /* S0 to S15, FPSCR and a pad follow the eight words */
    uint32_t limit = in.status[(exc & 4u) ? 5 : 4];
    if (cfsr & CFSR_STKOF) flags |= CD_F_SP_BELOW;
    /* An instruction that ran into the limit leaves room for the frame now and then, and then the frame is good. When the push of the frame
     * hits the limit, the hardware sets the stack pointer to the limit itself; that is how the two are told apart. */
    if ((cfsr & CFSR_STACKING) || ((cfsr & CFSR_STKOF) && frame_addr <= limit)) {   /* no frame: what lies there is older stack, so copy it as stack */
        flags |= CD_F_NOT_PUSHED;
        if (!(frame_addr & 3u) && in_ram(frame_addr, 4u)) copy_stack(&in, frame_addr);
    } else
#define CD_FRAME_BYTES frame_bytes
#else
#define CD_FRAME_BYTES 32u
#endif
    if ((frame_addr & 3u) == 0 && in_ram(frame_addr, CD_FRAME_BYTES)) {
        const volatile uint32_t *f = (const volatile uint32_t *) frame_addr;
        for (uint32_t i = 0; i < 8; i++) fr[i] = f[i];
        in.frame = fr;
        copy_stack(&in, frame_addr + CD_FRAME_BYTES + ((fr[7] >> 9) & 1u) * 4u);   /* xPSR bit 9: the hardware added 4 bytes of alignment */
    }
    in.flags_extra = flags;
    in.cycles = cyc_since(t0);
    if (crashdump_store(&in, g_build_id, g_boot_cause)) {
#if CRASHDUMP_ENABLE_FLASH
        (void) crashdump_flash_store_hook(g_rec, CRASHDUMP_RECORD_WORDS);
#endif
    }
    g_total_cycles = cyc_since(t0);
    SCS_AIRCR = 0x05FA0004u;                                                 /* VECTKEY | SYSRESETREQ */
    __asm volatile("dsb");
    for (;;) { }
}

void crashdump_soft_fault(void)
{
    crashdump_soft_marker = 0x50F7u;
    __asm volatile(".short 0xDEFE");     /* UDF #0xFE: an undefined instruction, taken as a HardFault */
    for (;;) { }
}

/* The fault entry. File-scope assembly so that no compiler prologue touches the faulting stack or a register. Thumb-1 only, except the stack-limit registers on the Cortex-M33. */
__asm__(
    ".syntax unified\n"
    ".thumb\n"
    ".section .text.crashdump_entry,\"ax\",%progbits\n"
    ".align 2\n"
    ".global HardFault_Handler\n"
    ".type HardFault_Handler, %function\n"
    ".thumb_func\n"
    "HardFault_Handler:\n"
    "    movs r0, #1\n"                       /* CD_KIND_HARDFAULT */
    "    b    crashdump_entry\n"
#if CRASHDUMP_NMI
    ".global NMI_Handler\n"
    ".type NMI_Handler, %function\n"
    ".thumb_func\n"
    "NMI_Handler:\n"
    "    movs r0, #2\n"                       /* CD_KIND_NMI */
#endif
    ".thumb_func\n"
    "crashdump_entry:\n"
    "    ldr  r1, =0xE000E018\n"              /* SysTick current value: the entry timestamp */
    "    ldr  r1, [r1]\n"
    "    ldr  r2, =crashdump_state+" CD_STR(CRASHDUMP_CRASH_STACK_BYTES) "\n"
    "    stmia r2!, {r4-r7}\n"                /* r4..r11 are still the faulting code's */
    "    mov  r4, r8\n"
    "    mov  r5, r9\n"
    "    mov  r6, r10\n"
    "    mov  r7, r11\n"
    "    stmia r2!, {r4-r7}\n"
    "    str  r0, [r2, #0]\n"                 /* kind */
    "    str  r1, [r2, #4]\n"                 /* entry timestamp */
    "    mov  r3, lr\n"
    "    str  r3, [r2, #8]\n"                 /* EXC_RETURN */
#if CRASHDUMP_V8M
    "    mrs  r3, msplim\n"
    "    str  r3, [r2, #12]\n"
    "    mrs  r3, psplim\n"
    "    str  r3, [r2, #16]\n"
    "    movs r3, #0\n"
    "    msr  msplim, r3\n"                   /* the crash stack may lie below the application's limit */
    "    ldr  r1, =0xE000EF34\n"              /* FPCCR: clear LSPACT (bit 0), so no FPU register is written to the faulting stack from here on */
    "    ldr  r3, [r1]\n"
    "    lsrs r3, r3, #1\n"
    "    lsls r3, r3, #1\n"
    "    str  r3, [r1]\n"
    "    mov  r3, lr\n"
#endif
    "    mrs  r0, msp\n"
    "    mrs  r1, psp\n"
    "    movs r2, #4\n"
    "    tst  r3, r2\n"                       /* EXC_RETURN bit 2: the faulting code used PSP */
    "    beq  1f\n"
    "    mov  r2, r1\n"
    "    b    2f\n"
    "1:  mov  r2, r0\n"
    "2:  ldr  r3, =crashdump_state+" CD_STR(CRASHDUMP_CRASH_STACK_BYTES) "\n"
    "    mov  sp, r3\n"                       /* from here on the faulting stack is never used again */
    "    bl   crashdump_capture\n"
    ".ltorg\n"
);

#endif /* __arm__ */
