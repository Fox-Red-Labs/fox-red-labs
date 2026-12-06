/* Shim: file-descriptor calls Kilo uses; the board's versions are in posix.c. */
#ifndef FRL_SHIM_UNISTD_H
#define FRL_SHIM_UNISTD_H
#include <stddef.h>
#include <sys/types.h>
#ifndef FRL_HAVE_SSIZE
typedef int ssize_t;
#endif
#define STDIN_FILENO 0
#define STDOUT_FILENO 1
#define STDERR_FILENO 2
ssize_t read(int fd, void *buf, size_t n);
ssize_t write(int fd, const void *buf, size_t n);
int close(int fd);
int isatty(int fd);
int ftruncate(int fd, long len);
#endif
