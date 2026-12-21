/*
 * Bootloader for the LP-MSPM0G5187: two application slots and a confirm log in the one 128 kB bank, update over the probe's serial port (UC0, PA10 and PA11).
 * Runs from flash and writes flash in the same bank, which is safe because the SDK's erase and program commands execute from RAM (.TI.ramfunc) and no
 * interrupt is enabled. Never erases or programs its own sectors, never touches NONMAIN. No interrupts, no RTOS. See common/uu.h for the map.
 *
 * Boot choice: among the slots whose header and image check out (CRC-32), the highest version that is confirmed boots; a version that is not confirmed
 * boots once as a trial (the bootloader programs the slot's trial word first); a version that already had its trial and never confirmed is skipped, so the
 * next reset lands on the older image (the rollback). If nothing is allowed, the highest valid image boots as a last resort; if nothing is valid, the
 * bootloader stays in update mode.
 * Update window: for BL_WINDOW_MS after reset the bootloader listens for a hello frame; a request left in RAM by the application skips the wait.
 *
 * Host link frame: A5, type, length (2 bytes, little endian), payload, CRC-32 (4 bytes) over type, length and payload.
 *   H hello             -> h  state
 *   S start  version, length, image_crc      erases the target slot's header sector -> A
 *   D data   offset, up to 1024 bytes         -> A (code, next offset); a bad frame or a wrong offset answers with the next offset it wants
 *   E end                                    reads the written image back, compares its CRC, writes the header last -> A, then resets
 *   G go                                     -> A, then boots the normal way
 */
#include <string.h>
#include "ti_msp_dl_config.h"
#include "uu.h"
#include "crctab.h"
#ifdef UU_SIGNED
#include "lms_verify.h"
#include "pubkey.h"          /* bl_pubkey[60], made by build.sh from the public half of the signing key */
#endif

#ifndef BL_WINDOW_MS
#define BL_WINDOW_MS 50U
#endif
#ifndef BL_IDLE_S
#define BL_IDLE_S 20U         /* in update mode with no frame for this long: boot normally */
#endif
#define BL_VERSION 1U
#define CYC_PER_MS (CPUCLK_FREQ / 1000U)
#define MAX_DATA 1024U

/* ---------------------------------------------------------------- time: SysTick, 24 bits, polled often enough not to miss a wrap (83.9 ms at 200 MHz) */
static uint64_t g_cyc;       /* accumulated full wraps, in cycles */
static uint32_t g_last;      /* last SysTick value seen */
static uint64_t now(void) {
    uint32_t v = SysTick->VAL & 0x00FFFFFFU;
    if (SysTick->CTRL & SysTick_CTRL_COUNTFLAG_Msk) { /* a wrap happened since the last read of CTRL */
        g_cyc += 0x01000000U;
    }
    g_last = v;
    return g_cyc + (0x00FFFFFFU - v);
}
static void tick_init(void) { SysTick->LOAD = 0x00FFFFFFU; SysTick->VAL = 0U; SysTick->CTRL = SysTick_CTRL_CLKSOURCE_Msk | SysTick_CTRL_ENABLE_Msk; g_cyc = 0; (void)SysTick->CTRL; }

/* ---------------------------------------------------------------- CRC-32 */
static uint32_t crc32_upd(uint32_t crc, const uint8_t* p, uint32_t n) {
    crc = ~crc;
    while (n--) crc = uu_crctab[(crc ^ *p++) & 0xFFU] ^ (crc >> 8);
    return ~crc;
}

/* ---------------------------------------------------------------- UART */
static int rx_ready(void) { return !DL_UART_isRXFIFOEmpty(UART_0_INST); }
static uint8_t rx_get(void) { return (uint8_t)DL_UART_receiveData(UART_0_INST); }
static void tx_byte(uint8_t b) { while (DL_UART_isTXFIFOFull(UART_0_INST)) {} DL_UART_transmitData(UART_0_INST, b); }
static void tx_wait(void) { while (!DL_UART_isTXFIFOEmpty(UART_0_INST) || DL_UART_isBusy(UART_0_INST)) {} }

/* ---------------------------------------------------------------- frames */
static uint8_t g_pl[4U + MAX_DATA + 8U];
static uint16_t g_pl_len;
static uint8_t g_type;

/* poll for one frame; 1 = good frame in g_type/g_pl, 0 = nothing yet, -1 = bad CRC (a frame ended but did not check out) */
static int g_st; static uint32_t g_n, g_need; static uint8_t g_hdr[3]; static uint32_t g_crc_in, g_crc_acc; static uint8_t g_cb[4];
static int frame_poll(void) {
    while (rx_ready()) {
        uint8_t b = rx_get();
        switch (g_st) {
        case 0: if (b == UU_SOF) { g_st = 1; g_n = 0; } break;
        case 1: g_hdr[g_n++] = b; if (g_n == 3U) {
                    g_need = (uint32_t)g_hdr[1] | ((uint32_t)g_hdr[2] << 8);
                    if (g_need > sizeof g_pl) { g_st = 0; return -1; }
                    g_type = g_hdr[0]; g_n = 0; g_st = (g_need == 0U) ? 3 : 2;
                } break;
        case 2: g_pl[g_n++] = b; if (g_n == g_need) { g_n = 0; g_st = 3; } break;
        default: g_cb[g_n++] = b; if (g_n == 4U) {
                    g_st = 0;
                    uint32_t c = crc32_upd(0, g_hdr, 3);
                    c = crc32_upd(c, g_pl, g_need);
                    uint32_t got = (uint32_t)g_cb[0] | ((uint32_t)g_cb[1] << 8) | ((uint32_t)g_cb[2] << 16) | ((uint32_t)g_cb[3] << 24);
                    if (c == got) { g_pl_len = (uint16_t)g_need; return 1; }
                    return -1;
                } break;
        }
    }
    return 0;
}
static void send_frame(uint8_t type, const uint8_t* pl, uint16_t n) {
    uint8_t h[3] = { type, (uint8_t)n, (uint8_t)(n >> 8) };
    uint32_t c = crc32_upd(crc32_upd(0, h, 3), pl, n);
    tx_byte(UU_SOF); for (int i = 0; i < 3; i++) tx_byte(h[i]);
    for (uint16_t i = 0; i < n; i++) tx_byte(pl[i]);
    for (int i = 0; i < 4; i++) tx_byte((uint8_t)(c >> (8 * i)));
}
static void put32(uint8_t* p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24); }
static uint32_t get32(const uint8_t* p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }

/* ---------------------------------------------------------------- slots */
typedef struct { int valid; uint32_t version, length, crc, base; int confirmed, trial_used; } slot_t;
static slot_t g_slot[2];
static uint32_t g_verify_cycles;
static const uint32_t SLOT_BASE[2] = { UU_SLOT_A, UU_SLOT_B };

static const uint32_t* WORDS(uint32_t a) { return (const uint32_t*)a; }

static int meta_confirmed(uint32_t version, uint32_t crc) {
    for (uint32_t a = UU_META_BASE; a < UU_META_BASE + UU_META_SIZE; a += 16U) {
        const uint32_t* r = WORDS(a);
        if (r[0] == UU_CONF_MAGIC && r[1] == version && r[2] == crc && r[3] == crc32_upd(0, (const uint8_t*)r, 12)) return 1;
    }
    return 0;
}

static void scan_slot(int i) {
    slot_t* s = &g_slot[i];
    const uu_hdr_t* h = (const uu_hdr_t*)SLOT_BASE[i];
    memset(s, 0, sizeof *s);
    if (h->magic != UU_HDR_MAGIC || h->fmt != 1U || h->slot_base != SLOT_BASE[i] + UU_IMG_OFS) return;
    if (h->hdr_crc != crc32_upd(0, (const uint8_t*)h, 60)) return;
    if (h->length == 0U || h->length > UU_MAX_IMAGE) return;
    uint64_t t0 = now();
    uint32_t c = crc32_upd(0, (const uint8_t*)(SLOT_BASE[i] + UU_IMG_OFS), h->length);
    g_verify_cycles += (uint32_t)(now() - t0);
    if (c != h->image_crc) return;
    s->valid = 1; s->version = h->version; s->length = h->length; s->crc = h->image_crc; s->base = SLOT_BASE[i] + UU_IMG_OFS;
    s->confirmed = meta_confirmed(h->version, h->image_crc);
    const uint32_t* t = WORDS(SLOT_BASE[i] + UU_TRIAL_OFS);
    s->trial_used = (t[0] == UU_TRIAL_MAGIC);
}

#ifdef UU_SIGNED
static uint32_t g_sig_cycles;
/* 1: the image at base ends in a signature by our key over this version, this address and this program */
static int sig_ok(uint32_t base, uint32_t version, uint32_t length) {
    uint32_t pre[4]; lms_part m[2]; uint64_t t0 = now(); int ok;
    if (length <= UU_SIG_LEN || length > UU_MAX_IMAGE) return 0;
    pre[0] = UU_SIG_MAGIC; pre[1] = version; pre[2] = base; pre[3] = length - UU_SIG_LEN;
    m[0].p = (const uint8_t*)pre; m[0].n = sizeof pre; m[1].p = (const uint8_t*)base; m[1].n = pre[3];
    ok = lms_hss_verify(bl_pubkey, (const uint8_t*)base + pre[3], UU_SIG_LEN, m, 2);
    g_sig_cycles = (uint32_t)(now() - t0);
    return ok;
}
#endif

/* the newest confirmed valid slot, or -1 */
static int good_slot(void) {
    int best = -1;
    for (int i = 0; i < 2; i++) if (g_slot[i].valid && g_slot[i].confirmed && (best < 0 || g_slot[i].version > g_slot[best].version)) best = i;
    return best;
}
/* slot to boot: returns -1 if none valid; *trial and *last tell how */
static int pick_by_version(int* trial, int* last) {
    *trial = 0; *last = 0;
    int order[2] = { 0, 1 };
    if (g_slot[1].valid && (!g_slot[0].valid || g_slot[1].version > g_slot[0].version)) { order[0] = 1; order[1] = 0; }
    for (int k = 0; k < 2; k++) {
        int i = order[k];
        if (!g_slot[i].valid) continue;
        if (g_slot[i].confirmed) return i;
        if (!g_slot[i].trial_used) { *trial = 1; return i; }
    }
    for (int k = 0; k < 2; k++) if (g_slot[order[k]].valid) { *last = 1; return order[k]; }
    return -1;
}
static int pick_boot(int* trial, int* last) {
#ifdef UU_SIGNED
    int i;                                                     /* only the slot about to run is checked: one signature check per start */
    while ((i = pick_by_version(trial, last)) >= 0 && !sig_ok(g_slot[i].base, g_slot[i].version, g_slot[i].length)) g_slot[i].valid = 0;
    return i;
#else
    return pick_by_version(trial, last);
#endif
}
/* slot an update writes: never the newest confirmed one */
static int target_slot(void) {
    int g = good_slot();
    if (g >= 0) return 1 - g;
    if (!g_slot[0].valid) return 0;
    if (!g_slot[1].valid) return 1;
    return g_slot[0].version <= g_slot[1].version ? 0 : 1;
}

/* ---------------------------------------------------------------- flash */
/* The SDK's ...FromRAM calls run the command and the wait for it in a RAM function (.TI.ramfunc, copied to RAM at start-up by the linker's BINIT table), so
 * the core never fetches from flash while the flash is busy. Only the slots may be written: nothing below UU_SLOT_A (the bootloader, the confirm log) is ever erased or programmed here. */
static uint32_t g_erase_cyc, g_erase_n, g_prog_cyc, g_prog_n;   /* time spent in the flash driver this session, for the README's numbers; g_prog_n counts 16-byte units */
static int in_slots(uint32_t addr, uint32_t n) { return addr >= UU_SLOT_A && addr + n <= UU_SLOT_B + UU_SLOT_SIZE; }
static int flash_prog(uint32_t addr, const uint8_t* p, uint32_t n) {   /* n multiple of 8, addr multiple of 8 */
    if (!in_slots(addr, n) || (addr & 7U) || (n & 7U)) return 0;
    uint64_t t0 = now();
    int r = 1;
    for (uint32_t o = 0; o < n && r; o += 8U) {
        uint32_t w[2]; memcpy(w, p + o, 8);
        DL_FlashCTL_executeClearStatus(FLASHCTL);
        DL_FlashCTL_unprotectSector(FLASHCTL, addr + o, DL_FLASHCTL_REGION_SELECT_MAIN);
        r = DL_FlashCTL_programMemoryFromRAM64WithECCGenerated(FLASHCTL, addr + o, w) == DL_FLASHCTL_COMMAND_STATUS_PASSED;
    }
    g_prog_cyc += (uint32_t)(now() - t0); g_prog_n += n / 16U;
    return r;
}
static int flash_erase(uint32_t addr) {
    if (!in_slots(addr, DL_FLASHCTL_SECTOR_SIZE)) return 0;
    uint64_t t0 = now();
    DL_FlashCTL_executeClearStatus(FLASHCTL);
    DL_FlashCTL_unprotectSector(FLASHCTL, addr, DL_FLASHCTL_REGION_SELECT_MAIN);
    int r = DL_FlashCTL_eraseMemoryFromRAM(FLASHCTL, addr, DL_FLASHCTL_COMMAND_SIZE_SECTOR) == DL_FLASHCTL_COMMAND_STATUS_PASSED;
    g_erase_cyc += (uint32_t)(now() - t0); g_erase_n++;
    return r;
}

static void mark_trial(int i) {
    static const uint32_t w[4] = { UU_TRIAL_MAGIC, UU_TRIAL_MAGIC, UU_TRIAL_MAGIC, UU_TRIAL_MAGIC };
    (void)flash_prog(SLOT_BASE[i] + UU_TRIAL_OFS, (const uint8_t*)w, 16);
}

/* ---------------------------------------------------------------- jump */
static void boot_slot(int i, int trial, int last, uint64_t t_start, uint32_t wait_cycles) {
    if (trial) mark_trial(i);
    tx_wait();
    volatile uu_bootinfo_t* bi = UU_BOOTINFO;
    bi->slot = (uint32_t)i; bi->trial = (uint32_t)trial; bi->last_resort = (uint32_t)last;
    bi->bl_cycles = (uint32_t)(now() - t_start); bi->verify_cycles = g_verify_cycles; bi->wait_cycles = wait_cycles;
    bi->request = 0; bi->magic = UU_BI_MAGIC;
#ifdef UU_SIGNED
    bi->sig_cycles = g_sig_cycles;
#endif
    SysTick->CTRL = 0U;
    uint32_t base = g_slot[i].base;
    SCB->VTOR = base;
    __DSB(); __ISB();
    __set_MSP(*(const uint32_t*)base);
    ((void (*)(void))(*(const uint32_t*)(base + 4U)))();
    for (;;) {}
}

/* ---------------------------------------------------------------- update session */
static struct { int active; uint32_t version, length, crc, next, erased_end; int slot; } g_ses;

static void reply_a(uint32_t code) { uint8_t p[8]; put32(p, code); put32(p + 4, g_ses.active ? g_ses.next : 0U); send_frame('A', p, 8); }

static void do_hello(void) {
    uint8_t p[60]; int g = good_slot(); int t = target_slot();
    put32(p, 1U); put32(p + 4, BL_VERSION); put32(p + 8, (uint32_t)t); put32(p + 12, SLOT_BASE[t] + UU_IMG_OFS);
    put32(p + 16, UU_MAX_IMAGE); put32(p + 20, g >= 0 ? g_slot[g].version : 0U);
    put32(p + 24, (uint32_t)g_ses.active); put32(p + 28, g_ses.version); put32(p + 32, g_ses.length); put32(p + 36, g_ses.crc); put32(p + 40, g_ses.next);
    put32(p + 44, g_erase_cyc / (CPUCLK_FREQ / 1000000U)); put32(p + 48, g_erase_n);
    put32(p + 52, g_prog_cyc / (CPUCLK_FREQ / 1000000U)); put32(p + 56, g_prog_n);
    send_frame('h', p, 60);
}

static void do_start(void) {
    if (g_pl_len != 12U) { reply_a(2); return; }
    uint32_t ver = get32(g_pl), len = get32(g_pl + 4), crc = get32(g_pl + 8);
    if (len == 0U || len > UU_MAX_IMAGE) { reply_a(4); return; }
    if (g_ses.active && g_ses.version == ver && g_ses.length == len && g_ses.crc == crc) { reply_a(0); return; }   /* same image again: resume at next */
#ifdef UU_SIGNED
    { int g = good_slot(); if (g >= 0 && ver <= g_slot[g].version) { reply_a(8); return; } }    /* an old image is still correctly signed: refuse to go back */
#endif
    int t = target_slot();
    g_ses.active = 0; g_ses.slot = t; g_ses.version = ver; g_ses.length = len; g_ses.crc = crc; g_ses.next = 0; g_ses.erased_end = 0;
    if (!flash_erase(SLOT_BASE[t])) { reply_a(5); return; }          /* header sector first: a reset from here on leaves this slot invalid */
    scan_slot(t);
    g_ses.active = 1; g_ses.erased_end = UU_IMG_OFS;
    reply_a(0);
}

static void do_data(void) {
    if (!g_ses.active || g_pl_len < 5U) { reply_a(2); return; }
    uint32_t off = get32(g_pl), n = (uint32_t)g_pl_len - 4U;
    if (off != g_ses.next) { reply_a(1); return; }              /* tells the host where to resume */
    if ((off & 7U) != 0U || n > MAX_DATA || off + n > g_ses.length) { reply_a(2); return; }
    uint32_t padded = (n + 7U) & ~7U;
    if (off + padded > UU_MAX_IMAGE) { reply_a(4); return; }
    memset(g_pl + 4U + n, 0xFF, padded - n);
    uint32_t addr = SLOT_BASE[g_ses.slot] + UU_IMG_OFS + off;
    while (g_ses.erased_end < (addr + padded - SLOT_BASE[g_ses.slot])) {   /* erase the next sector when the write reaches it */
        if (!flash_erase(SLOT_BASE[g_ses.slot] + g_ses.erased_end)) { reply_a(5); return; }
        g_ses.erased_end += DL_FLASHCTL_SECTOR_SIZE;
    }
    if (!flash_prog(addr, g_pl + 4U, padded)) { reply_a(6); return; }
    g_ses.next = off + n;
    reply_a(0);
}

static void do_end(void) {
    if (!g_ses.active || g_ses.next != g_ses.length) { reply_a(2); return; }
    uint32_t c = crc32_upd(0, (const uint8_t*)(SLOT_BASE[g_ses.slot] + UU_IMG_OFS), g_ses.length);
    if (c != g_ses.crc) { g_ses.active = 0; reply_a(3); return; }      /* refused: the header was never written, the slot stays invalid */
#ifdef UU_SIGNED
    if (!sig_ok(SLOT_BASE[g_ses.slot] + UU_IMG_OFS, g_ses.version, g_ses.length)) { g_ses.active = 0; reply_a(7); return; }   /* no header: the slot stays invalid */
#endif
    uu_hdr_t h; memset(&h, 0xFF, sizeof h);
    h.magic = UU_HDR_MAGIC; h.fmt = 1U; h.version = g_ses.version; h.length = g_ses.length; h.image_crc = g_ses.crc;
    h.slot_base = SLOT_BASE[g_ses.slot] + UU_IMG_OFS;
    for (int i = 0; i < 9; i++) h.reserved[i] = 0xFFFFFFFFU;
    h.hdr_crc = crc32_upd(0, (const uint8_t*)&h, 60);
    if (!flash_prog(SLOT_BASE[g_ses.slot], (const uint8_t*)&h, 64)) { reply_a(6); return; }
    g_ses.active = 0;
    reply_a(0);
    tx_wait();
    DL_SYSCTL_resetDevice(DL_SYSCTL_RESET_SYSRST);
    for (;;) {}
}

/* returns 1 if the host asked to go (boot the normal way), 0 if the idle limit passed */
static int update_loop(void) {
    uint64_t last_frame = now();
    for (;;) {
        int r = frame_poll();
        if (r == 1) {
            last_frame = now();
            switch (g_type) {
            case 'H': do_hello(); break;
            case 'S': do_start(); break;
            case 'D': do_data(); break;
            case 'E': do_end(); break;
            case 'G': reply_a(0); tx_wait(); return 1;
            default: reply_a(2); break;
            }
        } else if (r < 0) {
            last_frame = now();
            reply_a(1);                                          /* frame CRC failed: say where the transfer stands */
        } else if (now() - last_frame > (uint64_t)BL_IDLE_S * 1000U * CYC_PER_MS) {
            return 0;
        }
    }
}

int main(void) {
    tick_init();
    uint64_t t_start = now();
    SYSCFG_DL_init();
    volatile uu_bootinfo_t* bi = UU_BOOTINFO;
    int requested = (bi->request == UU_REQ_MAGIC);
    bi->request = 0;
    g_verify_cycles = 0;
    scan_slot(0); scan_slot(1);
    int trial, last; int pick = pick_boot(&trial, &last);

    uint32_t wait_cycles = 0;
    int enter = requested || pick < 0;
    if (!enter) {
        uint64_t w0 = now();
        while (now() - w0 < (uint64_t)BL_WINDOW_MS * CYC_PER_MS) {
            if (frame_poll() == 1 && g_type == 'H') { do_hello(); enter = 1; break; }
        }
        wait_cycles = (uint32_t)(now() - w0);
    }
    if (enter) {
        if (update_loop()) {                                   /* host said go */
            scan_slot(0); scan_slot(1);
            pick = pick_boot(&trial, &last);
        }
        if (pick < 0) { scan_slot(0); scan_slot(1); pick = pick_boot(&trial, &last); }
    }
    if (pick < 0) { for (;;) { if (update_loop()) { scan_slot(0); scan_slot(1); pick = pick_boot(&trial, &last); if (pick >= 0) break; } } }
    boot_slot(pick, trial, last, t_start, wait_cycles);
    return 0;
}
