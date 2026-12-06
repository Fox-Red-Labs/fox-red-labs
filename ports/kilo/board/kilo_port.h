/* What the Kilo port adds underneath kilo.c (everything is in posix.c, kilo_wrap.c and main.c). */
#ifndef KILO_PORT_H
#define KILO_PORT_H
#include <stddef.h>
#include <stdio.h>
#include <sys/types.h>
#include <setjmp.h>
#include <time.h>
ssize_t kilo_read(int fd, void *buf, size_t n);
ssize_t kilo_write(int fd, const void *buf, size_t n);
int kilo_open(const char *path, int flags, ...);
int kilo_close(int fd);
int kilo_isatty(int fd);
int kilo_ftruncate(int fd, long len);
int kilo_ioctl(int fd, unsigned long req, ...);
int kilo_tcgetattr(int fd, void *t);
int kilo_tcsetattr(int fd, int act, const void *t);
FILE *kilo_fopen(const char *path, const char *mode);
int kilo_fclose(FILE *fp);
ssize_t kilo_getline(char **line, size_t *cap, FILE *fp);
time_t kilo_time(time_t *t);
void kilo_exit(int status);
int kilo_atexit(void (*fn)(void));
void *kilo_signal(int sig, void (*fn)(int));
void kilo_perror(const char *msg);
int kilo_printf(const char *fmt, ...);
int kilo_fprintf(FILE *fp, const char *fmt, ...);
int kilo_mem_ok(int key);
extern jmp_buf gRestart;
extern int gLoadTruncated;
int kilo_main(int argc, char **argv);
void kilo_mark_start(void);
#endif
