/* <fcntl.h>: TI's libc has none. These are the open() flag values of the GNU Arm Embedded Toolchain's newlib, the values
   SdFat's FsApiConstants.h lists when USE_FCNTL_H is on. The core has no file system and no open(): the constants are
   for libraries that use them as option bits (SdFat's oflag_t). */
#ifndef CORE_FCNTL_H
#define CORE_FCNTL_H
#define O_RDONLY   0x0
#define O_WRONLY   0x1
#define O_RDWR     0x2
#define O_ACCMODE  0x3
#define O_APPEND   0x8
#define O_CREAT    0x200
#define O_TRUNC    0x400
#define O_EXCL     0x800
#define O_SYNC     0x2000
#define O_NONBLOCK 0x4000
#endif
