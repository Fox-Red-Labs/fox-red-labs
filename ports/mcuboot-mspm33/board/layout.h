/* Main flash map shared by the bootloader, the application link and the host script. Flash is at 0x10000000 (1 MB, 2 kB sectors). */
#ifndef LAYOUT_H
#define LAYOUT_H
#define FLASH_BASE      0x10000000u
#define BL_BASE         0x10000000u   /* bootloader 64 kB */
#define BL_SIZE         0x00010000u
#define SLOT_SIZE       0x00020000u   /* 128 kB each */
#define PRIMARY_BASE    0x10010000u
#define SECONDARY_BASE  0x10030000u
#define IMG_HDR_SIZE    0x200u
#endif
