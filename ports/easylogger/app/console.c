/* Test console shared by the board and the Mac build. One command per line in, log lines and "#" control lines out.
 * Commands (all numbers decimal unless marked):
 *   PING | CFG | DEF | SYNC
 *   E <lvl> <tag> <text...>        one log line at level 0..5 (0 assert, 1 error, 2 warn, 3 info, 4 debug, 5 verbose)
 *   L <lvl> <n>                    one log line whose message is n pattern characters (0-9a-zA-Z repeated)
 *   H <width> <n>                  hex dump of the first n bytes of a known table, under the name "hex"
 *   R <text...>                    elog_raw
 *   F <lvl> | FT <tag> | FK <kw> | FL <tag> <lvl>     global level, tag, keyword and per-tag level filters
 *   FMT <lvl> <hex mask>           format fields shown for a level (bit 0 level, 1 tag, 2 time, 3 process, 4 thread, 5 file, 6 function, 7 line)
 *   CLR <0|1> | OUT <0|1> | LOCK <0|1>   colour, output enable, output lock enable
 *   BURST <main lines> <irq lines> <irq every n ms>
 *   TIME | TICKS | STACK | STACKRESET | LOCKMAX | LOCKRESET
 * Every command ends with a "#DONE <name>" line. Lines starting "#" never come from EasyLogger. */
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>
#include "elog.h"
#include "plat.h"

static const char pattern[] =
 "0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ"
 "0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ";
#define PATLEN (sizeof(pattern) - 1)
/* known bytes for the hex dump: byte i is (i*7+3) mod 256, with a printable run in the middle */
static const uint8_t hexsrc[64] = {
  3,10,17,24,31,38,45,52,59,66,73,80,87,94,101,108,115,122,129,136,143,150,157,164,171,178,185,192,199,206,213,220,
  'E','a','s','y','L','o','g','g','e','r',' ','1','2','3','~','!',  0,127,255,'A','Z','a','z','0','9','|','\\',' ','.','"','%','d'
};

static void reply(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
#include <stdarg.h>
static void reply(const char *fmt, ...)
{
    char b[128]; va_list ap; va_start(ap, fmt);
    int n = vsnprintf(b, sizeof b - 1, fmt, ap); va_end(ap);
    if (n < 0) n = 0; if (n > (int)sizeof b - 2) n = sizeof b - 2;
    b[n++] = '\n';
    plat_reply(b, n);
}

/* async and buffered modes hold lines back: push them out before a reply so the host sees them first */
static void pump(void)
{
#if defined(ELOG_ASYNC_OUTPUT_ENABLE)
    extern void elog_port_output(const char *log, size_t size);
    char b[48]; size_t n;
    while ((n = elog_async_get_line_log(b, sizeof b)) != 0) elog_port_output(b, n);
#elif defined(ELOG_BUF_OUTPUT_ENABLE)
    elog_flush();
#endif
}

#define LVL_FIRST 0
static const char *const known_tags[] = { "tagA", "tagB", "tagC", "alpha", "beta", "burst", "t", "long", "hex", "cfg" };

static void config_default(void)
{
    elog_set_output_enabled(true);
    elog_output_lock_enabled(true);
#ifdef ELOG_COLOR_ENABLE
    elog_set_text_color_enabled(true);
#endif
    elog_set_filter(ELOG_LVL_VERBOSE, "", "");
    for (unsigned i = 0; i < sizeof known_tags / sizeof known_tags[0]; i++) elog_set_filter_tag_lvl(known_tags[i], ELOG_FILTER_LVL_ALL);
    /* the format set of upstream's demo, without process and thread names (this port has none), plus the time field */
    elog_set_fmt(ELOG_LVL_ASSERT,  ELOG_FMT_ALL & ~ELOG_FMT_T_INFO & ~ELOG_FMT_P_INFO);
    elog_set_fmt(ELOG_LVL_ERROR,   ELOG_FMT_LVL | ELOG_FMT_TAG | ELOG_FMT_TIME);
    elog_set_fmt(ELOG_LVL_WARN,    ELOG_FMT_LVL | ELOG_FMT_TAG | ELOG_FMT_TIME);
    elog_set_fmt(ELOG_LVL_INFO,    ELOG_FMT_LVL | ELOG_FMT_TAG | ELOG_FMT_TIME);
    elog_set_fmt(ELOG_LVL_DEBUG,   ELOG_FMT_ALL & ~ELOG_FMT_TIME & ~ELOG_FMT_T_INFO & ~ELOG_FMT_P_INFO);
    elog_set_fmt(ELOG_LVL_VERBOSE, ELOG_FMT_ALL & ~ELOG_FMT_TIME & ~ELOG_FMT_T_INFO & ~ELOG_FMT_P_INFO);
}

/* ---- one emitter per level, so __FILE__, __FUNCTION__ and __LINE__ are the real ones; the host reads the line numbers from the @line markers ---- */
static void cmd_emit(int lvl, const char *tag, const char *text)
{
    switch (lvl) {
    case 0: elog_a(tag, "%s", text); break; /* @line E0 */
    case 1: elog_e(tag, "%s", text); break; /* @line E1 */
    case 2: elog_w(tag, "%s", text); break; /* @line E2 */
    case 3: elog_i(tag, "%s", text); break; /* @line E3 */
    case 4: elog_d(tag, "%s", text); break; /* @line E4 */
    case 5: elog_v(tag, "%s", text); break; /* @line E5 */
    }
}
static void cmd_long(int lvl, unsigned n)
{
    unsigned a = n > PATLEN ? PATLEN : n, b = n - a;
    switch (lvl) {
    case 0: elog_a("long", "%.*s%.*s", (int)a, pattern, (int)b, pattern); break; /* @line L0 */
    case 1: elog_e("long", "%.*s%.*s", (int)a, pattern, (int)b, pattern); break; /* @line L1 */
    case 2: elog_w("long", "%.*s%.*s", (int)a, pattern, (int)b, pattern); break; /* @line L2 */
    case 3: elog_i("long", "%.*s%.*s", (int)a, pattern, (int)b, pattern); break; /* @line L3 */
    case 4: elog_d("long", "%.*s%.*s", (int)a, pattern, (int)b, pattern); break; /* @line L4 */
    case 5: elog_v("long", "%.*s%.*s", (int)a, pattern, (int)b, pattern); break; /* @line L5 */
    }
}

/* ---- burst: numbered lines from the main loop and from the 1 ms timer interrupt at once ---- */
static volatile uint32_t isr_sent, isr_target, isr_every, isr_wait;
static uint32_t chk(char c, uint32_t n) { return (n * 2654435761u) ^ ((uint32_t)c * 40503u); }
static void burst_line(char c, uint32_t n)
{
    elog_i("burst", "%c%05lu %08lx", c, (unsigned long)n, (unsigned long)chk(c, n)); /* @line BURST */
}
static void burst_tick(void)
{
    if (isr_sent >= isr_target) return;
    if (++isr_wait < isr_every) return;
    isr_wait = 0;
    burst_line('I', ++isr_sent);
}

/* ---- timing: cycles per call ---- */
static void log_at(int lvl) { cmd_emit(lvl, "t", "timing"); }
static void cmd_time(void)
{
    static const char *const nm[] = { "assert", "error", "warn", "info", "debug", "verbose" };
    enum { N = 16 };
    uint32_t t0, d;
    /* filtered out: output disabled, tag filter that does not match, per-tag level silent, global level one below (levels 1..5) */
    for (int v = 0; v < 4; v++) {
        for (int lvl = 0; lvl <= 5; lvl++) {
            config_default();
            const char *what = "";
            switch (v) {
            case 0: elog_set_output_enabled(false); what = "off"; break;
            case 1: elog_set_filter_tag("zzz"); what = "tagfilter"; break;
            case 2: if (lvl == 0) continue; /* the "silent" level is 0 (assert): assert lines still print */ elog_set_filter_tag_lvl("t", ELOG_FILTER_LVL_SILENT); what = "taglevel"; break;
            case 3: if (lvl == 0) continue; elog_set_filter_lvl(lvl - 1); what = "globallevel"; break;
            }
            t0 = plat_cycles();
            for (int i = 0; i < N; i++) log_at(lvl);
            d = (plat_cycles() - t0) & plat_cycle_mask;
            reply("#T %s %s %lu", what, nm[lvl], (unsigned long)(d * 100 / N));   /* hundredths of a cycle per call */
        }
    }
    config_default();
    /* keyword filter that rejects: the whole line is built first */
    for (int lvl = 0; lvl <= 5; lvl++) {
        config_default(); elog_set_filter_kw("zzz");
        t0 = plat_cycles(); for (int i = 0; i < N; i++) log_at(lvl); d = (plat_cycles() - t0) & plat_cycle_mask;
        reply("#T %s %s %lu", "keyword", nm[lvl], (unsigned long)(d * 100 / N));
    }
    /* printed: includes the wire time in direct mode */
    for (int lvl = 0; lvl <= 5; lvl++) {
        config_default(); pump();
        uint32_t b0 = plat_bytes_out(); t0 = plat_cycles();
        for (int i = 0; i < 4; i++) log_at(lvl);
        d = (plat_cycles() - t0) & plat_cycle_mask;
        uint32_t nb = plat_bytes_out() - b0;
        pump();
        reply("#T %s %s %lu %lu", "printed", nm[lvl], (unsigned long)(d * 100 / 4), (unsigned long)(nb / 4));
    }
    config_default();
}

/* ---- command line ---- */
static int tok(char **p, char **out)   /* next space-separated word */
{
    while (**p == ' ') (*p)++;
    if (!**p) { *out = *p; return 0; }
    *out = *p;
    while (**p && **p != ' ') (*p)++;
    if (**p) *(*p)++ = 0;
    return 1;
}
static long num(const char *s, int base) { long v = 0; int neg = 0; if (*s == '-') { neg = 1; s++; } for (; *s; s++) { int d = *s <= '9' ? *s - '0' : (*s | 32) - 'a' + 10; if (d < 0 || d >= base) break; v = v * base + d; } return neg ? -v : v; }

static void cfg_line(void)
{
    reply("#CFG name=%s version=%s linebuf=%d color=%d tagmax=%d kwmax=%d tags=%d newline=%d mode=%s time=ms8",
          plat_name, ELOG_SW_VERSION, ELOG_LINE_BUF_SIZE,
#ifdef ELOG_COLOR_ENABLE
          1,
#else
          0,
#endif
          ELOG_FILTER_TAG_MAX_LEN, ELOG_FILTER_KW_MAX_LEN, ELOG_FILTER_TAG_LVL_MAX_NUM, (int)strlen(ELOG_NEWLINE_SIGN),
#if defined(ELOG_ASYNC_OUTPUT_ENABLE)
          "async"
#elif defined(ELOG_BUF_OUTPUT_ENABLE)
          "buffered"
#else
          "direct"
#endif
          );
}

static void run(char *line)
{
    char *p = line, *c, *a, *b, *d;
    tok(&p, &c);
    if (!*c) return;
    if (!strcmp(c, "PING")) { }
    else if (!strcmp(c, "CFG")) cfg_line();
    else if (!strcmp(c, "DEF")) config_default();
    else if (!strcmp(c, "SYNC")) { }
    else if (!strcmp(c, "E")) { tok(&p, &a); tok(&p, &b); while (*p == ' ') p++; cmd_emit((int)num(a, 10), b, p); }
    else if (!strcmp(c, "L")) { tok(&p, &a); tok(&p, &b); cmd_long((int)num(a, 10), (unsigned)num(b, 10)); }
    else if (!strcmp(c, "H")) { tok(&p, &a); tok(&p, &b); elog_hexdump("hex", (uint8_t)num(a, 10), hexsrc, (uint16_t)num(b, 10)); }
    else if (!strcmp(c, "R")) { while (*p == ' ') p++; elog_raw("%s\n", p); }
    else if (!strcmp(c, "F")) { tok(&p, &a); elog_set_filter_lvl((uint8_t)num(a, 10)); }
    else if (!strcmp(c, "FT")) { tok(&p, &a); elog_set_filter_tag(a); }
    else if (!strcmp(c, "FK")) { tok(&p, &a); elog_set_filter_kw(a); }
    else if (!strcmp(c, "FL")) { tok(&p, &a); tok(&p, &b); elog_set_filter_tag_lvl(a, (uint8_t)num(b, 10)); }
    else if (!strcmp(c, "FMT")) { tok(&p, &a); tok(&p, &b); elog_set_fmt((uint8_t)num(a, 10), (size_t)num(b, 16)); }
    else if (!strcmp(c, "CLR")) { tok(&p, &a);
#ifdef ELOG_COLOR_ENABLE
        elog_set_text_color_enabled(num(a, 10) != 0);
#endif
    }
    else if (!strcmp(c, "OUT")) { tok(&p, &a); elog_set_output_enabled(num(a, 10) != 0); }
    else if (!strcmp(c, "LOCK")) { tok(&p, &a); elog_output_lock_enabled(num(a, 10) != 0); }
    else if (!strcmp(c, "BURST")) {
        tok(&p, &a); tok(&p, &b); tok(&p, &d);
        uint32_t nm = (uint32_t)num(a, 10); isr_target = (uint32_t)num(b, 10); isr_every = (uint32_t)num(d, 10); if (!isr_every) isr_every = 1;
        isr_sent = 0; isr_wait = 0;
        plat_tick_hook(burst_tick);
        for (uint32_t i = 1; i <= nm; i++) { burst_line('M', i); pump(); }
        while (isr_sent < isr_target) pump();
        plat_tick_hook(0);
    }
    else if (!strcmp(c, "TIME")) cmd_time();
    else if (!strcmp(c, "TICKS")) { uint32_t m = plat_ms(); reply("#TICKS ms=%lu cyc=%lu", (unsigned long)m, (unsigned long)plat_cycles()); }
    else if (!strcmp(c, "STACK")) { uint32_t t; uint32_t pk = plat_stack_peak(&t); reply("#STACK peak=%lu of=%lu", (unsigned long)pk, (unsigned long)t); }
    else if (!strcmp(c, "STACKRESET")) plat_stack_reset();
    else if (!strcmp(c, "LOCKMAX")) reply("#LOCKMAX %lu", (unsigned long)plat_lock_max());
    else if (!strcmp(c, "LOCKRESET")) plat_lock_max_reset();
    else { reply("#ERR unknown %s", c); }
    pump();
    reply("#DONE %s", c);
}

void console_main(void)
{
    static char line[96];
    unsigned n = 0;
    elog_init();
    config_default();
    elog_start();
    pump();
    reply("#READY");
    for (;;) {
        int ch = plat_getc();
        if (ch < 0) return;
        if (ch == '\r') continue;
        if (ch == '\n') { line[n] = 0; n = 0; run(line); continue; }
        if (n < sizeof line - 1) line[n++] = (char)ch;
    }
}
