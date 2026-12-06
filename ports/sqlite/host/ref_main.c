/* Fox Red Labs: the same SQL prompt (shell/sqlshell.c) built for the Mac, reading lines from a file or stdin.
 * Used for the timing comparison: same SQLite version, same statements, same row and OK/ERR line format.
 * Build: host/build_ref.sh */
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "sqlite3.h"
#include "../shell/sqlshell.h"

void sh_write(const char *s, int n) { fwrite(s, 1, (size_t)n, stdout); }
uint64_t sh_now_us(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (uint64_t)t.tv_sec * 1000000u + (uint64_t)t.tv_nsec / 1000u; }

int main(int argc, char **argv) {
  FILE *f = argc > 1 ? fopen(argv[1], "r") : stdin; char line[2048];
  if (!f) { perror("open"); return 1; }
  sqlite3_hard_heap_limit64(688128);  /* the board's heap, so the out-of-memory statement fails here too */
  if (sh_init() != SQLITE_OK) return 1;
  printf("SQLITE %s READY\n", sqlite3_libversion());
  while (fgets(line, sizeof line, f)) {
    size_t n = strlen(line); while (n && (line[n-1] == '\n' || line[n-1] == '\r')) line[--n] = 0;
    if (!n) continue;
    sh_line(line);
  }
  return 0;
}
