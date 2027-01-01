/*
 * Lua 5.4 on the LP-MSPM33C321A: line-editing REPL on the back-channel UART, a small `board` module, embedded scripts.
 * REPL keys: Backspace, Ctrl-U (clear line), Ctrl-C (drop line, or stop a running line), Up/Down (last 8 lines),
 * Ctrl-E (paste mode: everything up to Ctrl-D is one chunk, run without echo and without the Ctrl-C hook).
 */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <stdint.h>
#include "lua.h"
#include "lauxlib.h"
#include "lualib.h"
#include "board.h"

#ifndef FRL_HEAP_BYTES
#define FRL_HEAP_BYTES 163840
#endif
/* The C heap the linker gives, in bytes. A board file whose heap differs from the build's -DFRL_HEAP_BYTES defines this itself. */
__attribute__((weak)) const uint32_t board_heap_bytes = FRL_HEAP_BYTES;
extern const char *const frl_script_names[];
extern const char *const frl_script_text[];
extern const int frl_script_count;

/* ---- console output ---- */
void frl_write(const char *s, size_t l) { while (l--) board_putc((unsigned char)*s++); }
void frl_writeerr(const char *fmt, const char *p)
{
    char b[160]; snprintf(b, sizeof b, fmt, p); frl_write(b, strlen(b));
}

/* ---- allocator: libc malloc under a byte counter, so free memory can be reported ---- */
static size_t heap_used;
static void *l_alloc(void *ud, void *ptr, size_t osize, size_t nsize)
{
    (void)ud;
    if (nsize == 0) { if (ptr) { heap_used -= osize; free(ptr); } return NULL; }
    void *n = realloc(ptr, nsize);
    if (n) heap_used += nsize - (ptr ? osize : 0);
    return n;
}
/* Largest block malloc still hands out (binary search), in bytes. */
static size_t heap_largest_free(void)
{
    size_t lo = 0, hi = board_heap_bytes;
    while (lo + 16 < hi) {
        size_t mid = (lo + hi) / 2; void *volatile p = malloc(mid);   /* volatile: the compiler may not drop a malloc and free pair */
        if (p) { free(p); lo = mid; } else hi = mid;
    }
    return lo;
}

/* ---- board module ---- */
static int ledindex(lua_State *L)
{
    static const char *const names[] = { "red", "green", "blue", NULL };
    return luaL_checkoption(L, 1, NULL, names);
}
static int b_led(lua_State *L)
{
    int i = ledindex(L);
    if (lua_isnoneornil(L, 2)) { lua_pushboolean(L, board_led_get(i)); return 1; }
    board_led(i, lua_toboolean(L, 2));
    return 0;
}
static int b_millis(lua_State *L) { lua_pushinteger(L, board_ms()); return 1; }
static int b_cycles(lua_State *L) { lua_pushinteger(L, board_cycles()); return 1; }
static int b_sleep(lua_State *L)
{
    uint32_t t = board_ms(), ms = (uint32_t)luaL_checkinteger(L, 1);
    while (board_ms() - t < ms) {}
    return 0;
}
static int b_heap(lua_State *L)
{
    lua_pushinteger(L, (lua_Integer)heap_largest_free());
    lua_pushinteger(L, (lua_Integer)heap_used);
    lua_pushinteger(L, board_heap_bytes);
    return 3;
}
static int b_cpu(lua_State *L) { lua_pushinteger(L, board_cpu_hz); return 1; }
static int b_scripts(lua_State *L)
{
    lua_newtable(L);
    for (int i = 0; i < frl_script_count; i++) { lua_pushstring(L, frl_script_names[i]); lua_rawseti(L, -2, i + 1); }
    return 1;
}
static int run_chunk(lua_State *L, const char *text, const char *name, int hook);
static int b_run(lua_State *L)
{
    const char *n = luaL_checkstring(L, 1);
    for (int i = 0; i < frl_script_count; i++)
        if (strcmp(n, frl_script_names[i]) == 0) {
            if (run_chunk(L, frl_script_text[i], n, 0) != LUA_OK) return lua_error(L);
            return 0;
        }
    return luaL_error(L, "no script '%s' (board.scripts() lists them)", n);
}
static int b_reset(lua_State *L) { (void)L; board_reset(); return 0; }
static const luaL_Reg boardlib[] = {
    { "led", b_led }, { "millis", b_millis }, { "cycles", b_cycles }, { "sleep", b_sleep }, { "heap", b_heap },
    { "cpu_hz", b_cpu }, { "scripts", b_scripts }, { "run", b_run }, { "reset", b_reset }, { NULL, NULL }
};
static int luaopen_board(lua_State *L) { luaL_newlib(L, boardlib); return 1; }

/* ---- running chunks ---- */
static int msghandler(lua_State *L)
{
    const char *msg = lua_tostring(L, 1);
    if (msg == NULL) {
        if (luaL_callmeta(L, 1, "__tostring") && lua_type(L, -1) == LUA_TSTRING) return 1;
        msg = lua_pushfstring(L, "(error object is a %s value)", luaL_typename(L, 1));
    }
    luaL_traceback(L, L, msg, 1);
    return 1;
}
static void interrupt_hook(lua_State *L, lua_Debug *ar)
{
    (void)ar;
    int c;
    while ((c = board_getc()) >= 0)
        if (c == 3) { lua_sethook(L, NULL, 0, 0); luaL_error(L, "interrupted!"); }
}
static void report(lua_State *L, int status)
{
    if (status != LUA_OK) {
        const char *m = lua_tostring(L, -1);
        frl_write(m ? m : "(error)", m ? strlen(m) : 7); frl_write("\r\n", 2);
        lua_pop(L, 1);
    }
}
static int docall(lua_State *L, int narg, int nres, int hook)
{
    int base = lua_gettop(L) - narg;
    lua_pushcfunction(L, msghandler); lua_insert(L, base);
    if (hook) lua_sethook(L, interrupt_hook, LUA_MASKCOUNT, 20000);
    int st = lua_pcall(L, narg, nres, base);
    if (hook) lua_sethook(L, NULL, 0, 0);
    lua_remove(L, base);
    return st;
}
static int run_chunk(lua_State *L, const char *text, const char *name, int hook)
{
    int st = luaL_loadbufferx(L, text, strlen(text), name, "t");
    if (st == LUA_OK) st = docall(L, 0, 0, hook);
    return st;
}
static void print_results(lua_State *L)
{
    int n = lua_gettop(L);
    if (n > 0) {
        luaL_checkstack(L, LUA_MINSTACK, "too many results to print");
        lua_getglobal(L, "print"); lua_insert(L, 1);
        if (lua_pcall(L, n, 0, 0) != LUA_OK) report(L, LUA_ERRRUN);
    }
}

/* ---- line editor ---- */
#define LINEMAX 256
#define HIST 8
static char hist[HIST][LINEMAX]; static int hist_n;
static int echo_on = 1;
static void put(const char *s) { frl_write(s, strlen(s)); }
static void erase_line(int len) { while (len--) put("\b \b"); }

/* Reads one line into buf. Returns length, -1 for Ctrl-C, -2 for paste mode. */
static int readline(char *buf)
{
    int len = 0, hi = hist_n, esc = 0;
    for (;;) {
        int c = board_getc();
        if (c < 0) continue;
        if (esc == 1) { esc = (c == '[') ? 2 : 0; continue; }
        if (esc == 2) {
            esc = 0;
            if ((c == 'A' || c == 'B') && hist_n) {
                if (c == 'A' && hi > 0 && hist_n - hi < HIST) hi--;
                else if (c == 'B' && hi < hist_n) hi++;
                else continue;
                erase_line(len);
                if (hi == hist_n) len = 0;
                else { strcpy(buf, hist[hi % HIST]); len = (int)strlen(buf); put(buf); }
            }
            continue;
        }
        if (c == 27) { esc = 1; continue; }
        if (c == '\r' || c == '\n') {
            put("\r\n"); buf[len] = 0;
            if (len && (hist_n == 0 || strcmp(hist[(hist_n - 1) % HIST], buf))) { strcpy(hist[hist_n % HIST], buf); hist_n++; }
            return len;
        }
        if (c == 3) { put("^C\r\n"); return -1; }
        if (c == 5) return -2;
        if (c == 21) { erase_line(len); len = 0; continue; }
        if (c == 8 || c == 127) { if (len) { len--; put("\b \b"); } continue; }
        if (c >= 32 && c < 127 && len < LINEMAX - 1) { buf[len++] = (char)c; board_putc(c); }
    }
}
/* Paste mode: read bytes up to Ctrl-D into a malloc'd buffer. */
static char *read_paste(void)
{
    size_t cap = 1024, n = 0; char *b = malloc(cap);
    if (!b) return NULL;
    for (;;) {
        int c = board_getc();
        if (c < 0) continue;
        if (c == 4) break;
        if (c == 3) { free(b); return NULL; }
        if (c == '\r') c = '\n'; else if (c == '\n' && n && b[n - 1] == '\n') continue;
        if (n + 2 > cap) { char *nb = realloc(b, cap * 2); if (!nb) { free(b); return NULL; } b = nb; cap *= 2; }
        b[n++] = (char)c;
    }
    b[n] = 0; return b;
}

static int incomplete(lua_State *L, int st)
{
    if (st == LUA_ERRSYNTAX) {
        size_t lmsg; const char *msg = lua_tolstring(L, -1, &lmsg);
        if (lmsg >= 5 && strcmp(msg + lmsg - 5, "<eof>") == 0) { lua_pop(L, 1); return 1; }
    }
    return 0;
}
/* One statement or expression, possibly over several lines, like lua.c. */
static void repl_once(lua_State *L, const char *first)
{
    static char acc[2048]; char line[LINEMAX];
    snprintf(acc, sizeof acc, "return %s;", first);
    int st = luaL_loadbuffer(L, acc, strlen(acc), "=stdin");
    if (st != LUA_OK) {
        lua_pop(L, 1);
        snprintf(acc, sizeof acc, "%s", first);
        for (;;) {
            st = luaL_loadbuffer(L, acc, strlen(acc), "=stdin");
            if (!incomplete(L, st)) break;
            put(">> ");
            int n = readline(line);
            if (n == -1) return;
            if (n == -2) continue;
            if (strlen(acc) + strlen(line) + 2 >= sizeof acc) { put("input too long\r\n"); return; }
            strcat(acc, "\n"); strcat(acc, line);
        }
    }
    if (st == LUA_OK) { st = docall(L, 0, LUA_MULTRET, 1); if (st == LUA_OK) print_results(L); }
    report(L, st);
    lua_settop(L, 0);
}

static void openlibs(lua_State *L)
{
    static const luaL_Reg libs[] = {
        { LUA_GNAME, luaopen_base }, { LUA_COLIBNAME, luaopen_coroutine }, { LUA_TABLIBNAME, luaopen_table },
        { LUA_STRLIBNAME, luaopen_string }, { LUA_MATHLIBNAME, luaopen_math }, { LUA_UTF8LIBNAME, luaopen_utf8 },
        { "board", luaopen_board }, { NULL, NULL }
    };
    for (const luaL_Reg *l = libs; l->func; l++) { luaL_requiref(L, l->name, l->func, 1); lua_pop(L, 1); }
}

int main(void)
{
    board_init();
    lua_State *L = lua_newstate(l_alloc, NULL);
    if (!L) { put("lua: not enough memory\r\n"); for (;;) {} }
    openlibs(L);
    put("\r\n" LUA_COPYRIGHT "\r\n");
    {
        char b[96];
        snprintf(b, sizeof b, "%u MHz, %u bytes in use, board.scripts() lists the built-in scripts\r\n",
                 (unsigned)(board_cpu_hz / 1000000u), (unsigned)heap_used);
        put(b);
    }
    for (;;) {
        char line[LINEMAX];
        put("> ");
        int n = readline(line);
        if (n == -1) continue;
        if (n == -2) {
            put("paste, Ctrl-D to run\r\n");
            char *t = read_paste();
            if (!t) { put("paste dropped\r\n"); continue; }
            int st = run_chunk(L, t, "=paste", 0);
            free(t); report(L, st); lua_settop(L, 0);
            put("ok\r\n");
            continue;
        }
        if (n == 0) continue;
        repl_once(L, line);
    }
}
