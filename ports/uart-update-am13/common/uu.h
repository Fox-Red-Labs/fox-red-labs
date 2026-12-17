/*
 * UART update on the AM13E230: flash map, image header, confirm record and boot hand-over, shared by the bootloader, the application and the Mac tools
 * (host/mkimage.py repeats the numbers; keep them in step).
 *
 * Bank 0 (0x00000 to 0x3FFFF): bootloader at 0x0 (16 kB), then the confirm log at 0x4000 (one 2 kB sector), the rest unused.
 * Bank 1 (0x40000 to 0x7FFFF): slot A at 0x40000 and slot B at 0x60000, 128 kB each.
 * Why this split: the SDK's flash example never erases or programs the bank the code runs from. The bootloader runs from bank 0 and writes the slots in
 * bank 1. A confirmed application runs from bank 1 and writes its confirm record into bank 0. No code ever writes the bank it runs from.
 * Nothing here touches NONMAIN, so there is no hardware bank swap: the slots are two address ranges and the image is linked for the slot it lives in.
 */
#ifndef UU_H
#define UU_H
#include <stdint.h>

#define UU_BL_BASE      0x00000000U
#define UU_BL_SIZE      0x00004000U
#define UU_META_BASE    0x00004000U   /* confirm log, one sector, 16-byte records, written by the application only */
#define UU_META_SIZE    0x00000800U
#define UU_SLOT_A       0x00040000U
#define UU_SLOT_B       0x00060000U
#define UU_SLOT_SIZE    0x00020000U
#define UU_HDR_SIZE     0x00000800U   /* first sector of a slot: header at +0x00, trial word at +0x40 */
#define UU_TRIAL_OFS    0x00000040U
#define UU_IMG_OFS      0x00000800U   /* image (vector table first) starts here */
#define UU_MAX_IMAGE    (UU_SLOT_SIZE - UU_IMG_OFS)

#define UU_HDR_MAGIC    0x55524C46U   /* "FLRU" little endian */
#define UU_TRIAL_MAGIC  0x4C495254U   /* "TRIL" */
#define UU_CONF_MAGIC   0x4D464E43U   /* "CNFM" */

typedef struct {              /* 64 bytes, programmed as four 16-byte chunks after the image has checked out */
    uint32_t magic;
    uint32_t fmt;             /* 1 */
    uint32_t version;
    uint32_t length;          /* image bytes */
    uint32_t image_crc;       /* CRC-32 of the image bytes: integrity only, not authenticity */
    uint32_t slot_base;       /* address the image is linked for */
    uint32_t reserved[9];
    uint32_t hdr_crc;         /* CRC-32 of the first 60 bytes */
} uu_hdr_t;

typedef struct {              /* 16 bytes: one confirmed image */
    uint32_t magic, version, image_crc, rec_crc;   /* rec_crc = CRC-32 of the first 12 bytes */
} uu_conf_t;

/* RAM hand-over at the top of RAM_S (both linker files stop RAM_S 256 bytes short of its end) */
#define UU_BOOTINFO_ADDR 0x20017F00U
#define UU_BI_MAGIC      0x4E495442U   /* "BTIN": bootloader to application */
#define UU_REQ_MAGIC     0x41445055U   /* "UPDA": application to bootloader, enter update mode without the wait */
typedef struct {
    uint32_t magic;        /* UU_BI_MAGIC, written by the bootloader just before it jumps */
    uint32_t slot;         /* 0 = A, 1 = B */
    uint32_t trial;        /* 1: first boot of an image that has not confirmed itself */
    uint32_t last_resort;  /* 1: no allowed image, this one was booted anyway */
    uint32_t bl_cycles;    /* CPU cycles from the first line of the bootloader's main to the jump */
    uint32_t verify_cycles;/* part of bl_cycles spent on CRC checks of the images */
    uint32_t wait_cycles;  /* part of bl_cycles spent in the update window */
    uint32_t request;      /* application to bootloader: UU_REQ_MAGIC */
} uu_bootinfo_t;
#define UU_BOOTINFO ((volatile uu_bootinfo_t*)UU_BOOTINFO_ADDR)

/* host link */
#define UU_SOF 0xA5U
#endif
