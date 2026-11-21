/* Force-included in every Lua source file (-include). Lua's own headers let a build override these. */
#ifndef FRL_LUA_H
#define FRL_LUA_H
#include <stddef.h>
void frl_write(const char *s, size_t l);
void frl_writeerr(const char *fmt, const char *p);
#define lua_writestring(s, l)      frl_write((s), (l))
#define lua_writeline()            frl_write("\r\n", 2)
#define lua_writestringerror(s, p) frl_writeerr((s), (p))
#define lua_getlocaledecpoint()    '.'
#define luai_makeseed(L)           0x5eed1234u
#endif
