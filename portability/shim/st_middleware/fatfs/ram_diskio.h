/* A RAM disk for FatFs, in ST's Diskio_drvTypeDef shape: FATFS_LinkDriver(&RAMDISK_Driver, path). */
#ifndef FR_RAM_DISKIO_H
#define FR_RAM_DISKIO_H
#include "ff_gen_drv.h"
#ifndef FR_RAMDISK_SECTORS
#define FR_RAMDISK_SECTORS 192u       /* 96 kB at 512 B: ST's ff.c f_mkfs refuses smaller volumes (192 sectors passes, 180 does not, measured) */
#endif
extern const Diskio_drvTypeDef RAMDISK_Driver;
#endif
