#ifndef __SYSFLASH_H__
#define __SYSFLASH_H__
#include "mcuboot_config/mcuboot_config.h"
#define FLASH_AREA_BOOTLOADER 0
#define FLASH_AREA_IMAGE_0 1
#define FLASH_AREA_IMAGE_1 2
#define FLASH_AREA_IMAGE_SCRATCH 3
#define FLASH_AREA_IMAGE_PRIMARY(x) FLASH_AREA_IMAGE_0
#define FLASH_AREA_IMAGE_SECONDARY(x) FLASH_AREA_IMAGE_1
#endif
