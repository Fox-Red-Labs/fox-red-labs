/*
 * Test application for the UART update on the LP-AM13E230. It is linked for one slot (build.sh makes a copy for slot A and one for slot B).
 * Prints a banner with its version and how the bootloader started it, then a line a second. After CONFIRM_AFTER_MS it writes its confirm record into the
 * bootloader's log in bank 0 (it runs from bank 1, so it never writes the bank it runs from); built with -DNO_CONFIRM it never does, which is the
 * image the rollback test uses. Console commands: U = reboot into the bootloader's update mode, R = reset, V = print the banner.
 */
#include <string.h>
#include "device.h"
#include "ti_sdk_dl_config.h"
#include "dl_flash.h"
#include "uu.h"
#include "crctab.h"

#ifndef APP_VERSION
#define APP_VERSION 1
#endif
#ifndef CONFIRM_AFTER_MS
#define CONFIRM_AFTER_MS 2000U
#endif
#define CYC_PER_MS (CPUCLK_FREQ_HZ / 1000U)

static void putc_(char c) { while (DL_UART_isTXFIFOFull(UART_0_INST)) {} DL_UART_transmitData(UART_0_INST, (uint8_t)c); }
static void puts_(const char* s) { while (*s) { if (*s == '\n') putc_('\r'); putc_(*s++); } }
static void putu(unsigned long v) { char b[12]; unsigned n = 0; do { b[n++] = (char)('0' + (unsigned)(v % 10UL)); v /= 10UL; } while (v); while (n) putc_(b[--n]); }
static void flush_tx(void) { while (!DL_UART_isTXFIFOEmpty(UART_0_INST) || DL_UART_isBusy(UART_0_INST)) {} }

static uint32_t crc32_(const uint8_t* p, uint32_t n) { uint32_t c = ~0U; while (n--) c = uu_crctab[(c ^ *p++) & 0xFFU] ^ (c >> 8); return ~c; }

static uint32_t g_bi_slot, g_bi_trial, g_bi_last, g_bi_cycles, g_bi_verify, g_bi_wait, g_bi_ok;

static uint32_t my_slot_base(void) { return ((uint32_t)(uintptr_t)&my_slot_base >= UU_SLOT_B) ? UU_SLOT_B : UU_SLOT_A; }

static void banner(void) {
    puts_("APP v"); putu(APP_VERSION);
    puts_(" hdr="); putu(((const uu_hdr_t*)my_slot_base())->version);
    puts_(" slot="); putc_(my_slot_base() == UU_SLOT_A ? 'A' : 'B');
    puts_(" boot="); puts_(!g_bi_ok ? "direct" : g_bi_trial ? "trial" : g_bi_last ? "last-resort" : "confirmed");
    if (g_bi_ok) {
        puts_(" bl_us="); putu(g_bi_cycles / (CPUCLK_FREQ_HZ / 1000000U));
        puts_(" verify_us="); putu(g_bi_verify / (CPUCLK_FREQ_HZ / 1000000U));
        puts_(" wait_us="); putu(g_bi_wait / (CPUCLK_FREQ_HZ / 1000000U));
    }
    puts_("\n");
}

/* write this image's confirm record into the log; returns 0 on success, a DL_Flash status, or 100 if the record is already there */
static unsigned confirm(void) {
    const uu_hdr_t* h = (const uu_hdr_t*)my_slot_base();
    uu_conf_t r; r.magic = UU_CONF_MAGIC; r.version = h->version; r.image_crc = h->image_crc; r.rec_crc = crc32_((const uint8_t*)&r, 12);
    uint32_t free_at = 0;
    for (uint32_t a = UU_META_BASE; a < UU_META_BASE + UU_META_SIZE; a += 16U) {
        const uint32_t* w = (const uint32_t*)a;
        if (w[0] == r.magic && w[1] == r.version && w[2] == r.image_crc && w[3] == r.rec_crc) return 100;
        if (!free_at && w[0] == 0xFFFFFFFFU && w[1] == 0xFFFFFFFFU && w[2] == 0xFFFFFFFFU && w[3] == 0xFFFFFFFFU) free_at = a;
    }
    if (!free_at) { unsigned s = DL_Flash_eraseSector(UU_META_BASE); if (s) return s; free_at = UU_META_BASE; }   /* log full: start it again */
    return DL_Flash_program(free_at, (uint8_t*)&r, 16);
}

int main(void) {
    Device_Init();
    SYSCFG_DL_init();
    SysTick->LOAD = 0x00FFFFFFU; SysTick->VAL = 0U; SysTick->CTRL = SysTick_CTRL_CLKSOURCE_Msk | SysTick_CTRL_ENABLE_Msk;
    volatile uu_bootinfo_t* bi = UU_BOOTINFO;
    if (bi->magic == UU_BI_MAGIC) {
        g_bi_ok = 1; g_bi_slot = bi->slot; g_bi_trial = bi->trial; g_bi_last = bi->last_resort;
        g_bi_cycles = bi->bl_cycles; g_bi_verify = bi->verify_cycles; g_bi_wait = bi->wait_cycles;
        bi->magic = 0;
    }
    banner();
    uint32_t sec = 0, wraps = 0, ms_acc = 0; int confirmed = 0; uint32_t last = SysTick->VAL & 0x00FFFFFFU; (void)wraps;
    uint64_t ticks = 0;
    for (;;) {
        uint32_t v = SysTick->VAL & 0x00FFFFFFU;
        ticks += (last - v) & 0x00FFFFFFU; last = v;
        uint32_t ms = (uint32_t)(ticks / CYC_PER_MS);
        if (ms != ms_acc) {
            ms_acc = ms;
#ifndef NO_CONFIRM
            if (!confirmed && ms >= CONFIRM_AFTER_MS) {
                unsigned s = confirm(); confirmed = 1;
                puts_("CONFIRM v"); putu(APP_VERSION); puts_(" hdr="); putu(((const uu_hdr_t*)my_slot_base())->version); puts_(" status="); putu(s); puts_("\n");
            }
#endif
            if (ms / 1000U != sec) { sec = ms / 1000U; puts_("ALIVE v"); putu(APP_VERSION); puts_(" t="); putu(sec); puts_("\n"); }
        }
        if (!DL_UART_isRXFIFOEmpty(UART_0_INST)) {
            uint8_t c = (uint8_t)DL_UART_receiveData(UART_0_INST);
            if (c == 'U') { puts_("REBOOT update\n"); flush_tx(); bi->request = UU_REQ_MAGIC; DL_SYSCTL_resetDevice(DL_SYSCTL_RESET_SYS); }
            else if (c == 'R') { puts_("REBOOT\n"); flush_tx(); DL_SYSCTL_resetDevice(DL_SYSCTL_RESET_SYS); }
            else if (c == 'V') banner();
        }
    }
}
