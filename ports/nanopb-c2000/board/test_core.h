#ifndef TEST_CORE_H
#define TEST_CORE_H
void plat_putc(int c);                  /* one octet of text; '\n' becomes CR LF on the board */
extern unsigned long (*plat_cycles)(void);   /* 0 on the Mac (no timing lines) */
void test_main(void);                   /* runs every check, prints the lines, ends with NANOPB CHECK: ... */
#endif
