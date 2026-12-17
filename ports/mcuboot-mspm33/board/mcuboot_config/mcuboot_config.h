/* MCUboot configuration for the LP-MSPM33C321A as a plain first image in main flash (no customer secure code, no NONMAIN).
 * Swap using move, one image, ECDSA P-256 signatures, SHA-256 in software or in the SHAW block (build flag BL_HW_SHA). */
#ifndef __MCUBOOT_CONFIG_H__
#define __MCUBOOT_CONFIG_H__

#define MCUBOOT_USE_MSP_CRYPTO
#define MCUBOOT_SIGN_EC256
#define MCUBOOT_SWAP_USING_MOVE 1
#define MCUBOOT_VALIDATE_PRIMARY_SLOT
#define MCUBOOT_USE_FLASH_AREA_GET_SECTORS
#define MCUBOOT_MAX_IMG_SECTORS 128
#define MCUBOOT_IMAGE_NUMBER 1
#define MCUBOOT_HAVE_LOGGING 1
#define MCUBOOT_HAVE_ASSERT_H
#define MCUBOOT_WATCHDOG_FEED() do {} while (0)

#ifdef BL_HW_SHA
#define CSC_ENABLE_HW_SHA
#endif

#endif
