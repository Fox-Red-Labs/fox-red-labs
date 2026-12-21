/* <unistd.h>: TI's libc has none. The types and the two delay calls that Arduino libraries take from it (core_libc.cpp), and the
   standard descriptor numbers. There is no file or socket layer: read(), write() and close() are not declared. */
#ifndef CORE_UNISTD_H
#define CORE_UNISTD_H
#include <stddef.h>
#include <sys/types.h>
#include "core_libc.h"
#define STDIN_FILENO  0
#define STDOUT_FILENO 1
#define STDERR_FILENO 2
#endif
