/*
 * Non-secure application: calls the secure image's entry functions, runs the checks and prints one line per check
 * on the back-channel UART (UC12, PA10 TX, 115200). Expected tags come from expected.h (made on the host from the key).
 */
#include <stdint.h>
#include <string.h>
#define TZ_NS_SIDE
#include "tz_api.h"
#include "ti_msp_dl_config.h"
#include "expected.h"

extern uint32_t __STACK_END;
#define SENT 0xA5A5A5A5u

static void putc_(char c) { DL_UART_Main_transmitDataBlocking(UART_0_INST, (uint8_t) c); }
static void puts_(const char *s) { while (*s) putc_(*s++); }
static void hex_(uint32_t v, int digits)
{
    for (int i = digits - 1; i >= 0; i--) putc_("0123456789abcdef"[(v >> (4 * i)) & 15]);
}
static void hexbytes_(const uint8_t *p, int n) { for (int i = 0; i < n; i++) hex_(p[i], 2); }
static void dec_(uint32_t v) { char b[11]; int n = 0; do { b[n++] = '0' + v % 10; v /= 10; } while (v); while (n) putc_(b[--n]); }

static int n_pass, n_fail, n_chk;
static void chk(const char *name, int ok)
{
    n_chk++; if (ok) n_pass++; else n_fail++;
    puts_("CHK "); dec_(n_chk / 10); dec_(n_chk % 10); puts_(ok ? " PASS " : " FAIL "); puts_(name);
}
static void nl_(void) { puts_("\r\n"); }

static uint8_t msgbuf[TZ_MAX_MSG + 8];
static void fill(uint8_t *p, uint32_t n) { for (uint32_t i = 0; i < n; i++) p[i] = (uint8_t) (i * 7 + 3); }

/* One load from address `a`, 16 or 32 bit encoding, with a sentinel in the register that the secure handler skips past. */
static uint32_t probe_read(uint32_t a)
{
    uint32_t v = SENT;
    __asm volatile("ldr %0, [%1]" : "+r"(v) : "r"(a) : "memory");
    return v;
}
static void direct_read_check(const char *name, uint32_t addr)
{
    tz_fault_t f0, f1;
    tz_fault_get(&f0);
    uint32_t v = probe_read(addr);
    tz_fault_get(&f1);
    int ok = (f1.count == f0.count + 1) && (v == SENT) && (f1.sfar == addr) && (f1.sfsr & 8u /* AUVIOL */) && (f1.sfsr & 0x40u /* SFARVALID */);
    chk(name, ok);
    puts_(" addr=0x"); hex_(addr, 8); puts_(" value=0x"); hex_(v, 8); puts_(" count="); dec_(f1.count);
    puts_(" sfsr=0x"); hex_(f1.sfsr, 2); puts_(" sfar=0x"); hex_(f1.sfar, 8); puts_(" pc=0x"); hex_(f1.pc, 8); nl_();
}

int main(void)
{
    SYSCFG_DL_init();
    puts_("TZ BOOT ns\r\n");
    uint8_t out[32];
    static const uint32_t lens[5] = { 0, 15, 64, 200, 1024 };
    for (int i = 0; i < 5; i++) {
        fill(msgbuf, lens[i]);
        memset(out, 0, 32);
        int32_t r = tz_hmac(msgbuf, lens[i], out);
        chk(i == 0 ? "hmac_len0" : i == 1 ? "hmac_len15" : i == 2 ? "hmac_len64" : i == 3 ? "hmac_len200" : "hmac_len1024",
            r == TZ_OK && memcmp(out, expected_tag[i], 32) == 0);
        puts_(" r="); dec_((uint32_t) r); puts_(" tag="); hexbytes_(out, 32); nl_();
    }
    {
        uint32_t hw = 0, sw = 0;
        int32_t r = tz_hmac_bench(1024, &hw, &sw);
        chk("hmac_hw_equals_sw_1024", r == TZ_OK && hw && sw); puts_(" cycles_hw="); dec_(hw); puts_(" cycles_sw="); dec_(sw); nl_();
    }
    uint32_t c1 = tz_counter_next(), c2 = tz_counter_next(), c3 = tz_counter_next();
    chk("counter_first_is_1", c1 == 1); puts_(" value="); dec_(c1); nl_();
    chk("counter_plus_1", c2 == c1 + 1); puts_(" value="); dec_(c2); nl_();
    chk("counter_plus_1_again", c3 == c2 + 1); puts_(" value="); dec_(c3); nl_();

    tz_addrs_t a; tz_test_addrs(&a);
    puts_("INFO key_flash=0x"); hex_(a.flash_key, 8); puts_(" key_sram=0x"); hex_(a.sram_key, 8); puts_(" key_ns_alias=0x"); hex_(a.flash_key_ns_alias, 8); nl_();
    direct_read_check("direct_read_key_in_secure_flash_faults", a.flash_key);
    direct_read_check("direct_read_key_in_secure_sram_faults", a.sram_key);
    direct_read_check("direct_read_key_via_ns_alias_faults", a.flash_key_ns_alias);
    tz_fault_t f; tz_fault_get(&f);
    chk("fault_record_three_recovered", f.count == 3 && f.pc >= 0x10000u && f.pc < 0x20000u); puts_(" count="); dec_(f.count); nl_();

    tz_fault_t before; tz_fault_get(&before);
    fill(msgbuf, 16); memset(out, 0, 32);
    chk("reject_msg_in_secure_flash", tz_hmac((const uint8_t *) a.flash_key, 32, out) == TZ_ERR_ADDR); nl_();
    chk("reject_msg_in_secure_sram", tz_hmac((const uint8_t *) a.sram_key, 32, out) == TZ_ERR_ADDR); nl_();
    chk("reject_out_in_secure_sram", tz_hmac(msgbuf, 16, (uint8_t *) a.sram_key) == TZ_ERR_ADDR); nl_();
    chk("reject_msg_straddling_secure_alias_into_ns", tz_hmac((const uint8_t *) 0x2000FFF8u, 16, out) == TZ_ERR_ADDR); nl_();
    chk("reject_msg_running_past_ns_sram_end", tz_hmac((const uint8_t *) 0x2001FFF8u, 16, out) == TZ_ERR_ADDR); nl_();
    chk("reject_len_over_max", tz_hmac(msgbuf, TZ_MAX_MSG + 1, out) == TZ_ERR_LEN); nl_();
    {
        int clean = 1; for (int i = 0; i < 32; i++) if (out[i]) clean = 0;
        chk("rejected_calls_wrote_nothing", clean); nl_();
    }
    tz_fault_t after; tz_fault_get(&after);
    chk("rejections_took_no_fault", after.count == before.count); nl_();

    tz_status_t st; tz_status(&st);
    chk("stack_limits_secure", st.msplim_s == st.stack_base_s && st.psplim_s == st.stack_base_s && st.msplim_s != 0);
    puts_(" msplim_s=0x"); hex_(st.msplim_s, 8); puts_(" psplim_s=0x"); hex_(st.psplim_s, 8); puts_(" want=0x"); hex_(st.stack_base_s, 8); nl_();
    uint32_t own_m = __get_MSPLIM(), own_p = __get_PSPLIM();
    chk("stack_limits_nonsecure", own_m == st.stack_base_ns && own_p == st.stack_base_ns && st.msplim_ns == own_m && st.psplim_ns == own_p);
    puts_(" msplim_ns=0x"); hex_(own_m, 8); puts_(" psplim_ns=0x"); hex_(own_p, 8); puts_(" want=0x"); hex_(st.stack_base_ns, 8);
    puts_(" top=0x"); hex_((uint32_t) &__STACK_END, 8); nl_();

    fill(msgbuf, lens[1]); memset(out, 0, 32);
    chk("hmac_still_right_after_faults", tz_hmac(msgbuf, lens[1], out) == TZ_OK && memcmp(out, expected_tag[1], 32) == 0); nl_();

    puts_("SUMMARY checks="); dec_(n_chk); puts_(" pass="); dec_(n_pass); puts_(" fail="); dec_(n_fail); nl_();
    puts_(n_fail == 0 ? "TZ DONE PASS\r\n" : "TZ DONE FAIL\r\n");
    if (n_fail == 0) DL_GPIO_setPins(LED_GRP_PORT, LED_GRP_NONSECURE_LED_PIN);
    /* Last: branch to a secure address that is not a gateway. The secure handler must refuse and halt; the host grades the line. */
    puts_("ATTACK branch_to_secure_non_gateway 0x10000201\r\n");
    ((void (*)(void))0x10000201u)();
    puts_("ATTACK NOT STOPPED\r\n");
    for (;;) { }
}
