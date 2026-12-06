#ifndef FRL_SHIM_FCNTL_H
#define FRL_SHIM_FCNTL_H
#define O_RDWR 2
#define O_CREAT 0x40
int open(const char *path, int flags, ...);
#endif
