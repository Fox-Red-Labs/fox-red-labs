/* One-statement-per-line SQL prompt over any byte sink. Shared by the board image and the Mac reference runner. */
#ifndef SQLSHELL_H
#define SQLSHELL_H
#include <stdint.h>
void sh_write(const char *s, int n);   /* provided by the host of the shell: send bytes to the console */
uint64_t sh_now_us(void);              /* provided: microsecond clock */
int  sh_init(void);                    /* open the in-memory database; 0 on success */
void sh_line(const char *line);        /* run one line (a statement or a dot command), print ROW/OK/ERR lines */
extern void (*sh_extra)(const char *line);  /* optional hook for board-only dot commands (returns after printing its own OK/ERR) */
#endif
