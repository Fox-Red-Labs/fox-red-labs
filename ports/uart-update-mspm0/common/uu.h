/*
 * UART update on the LP-MSPM0G5187: flash map, image header, confirm record and boot hand-over, shared by the bootloader and the application.
 * Same header, record and hand-over structures as the AM13 port (ports/uart-update-am13/common/uu.h); only the numbers below and the RAM address differ.
 *
 * Main flash is one 128 kB bank of 1 kB sectors (0x00000 to 0x1FFFF):
 *   0x00000  bootloader, 8 kB                      written by the debugger only
 *   0x02000  confirm log, one 1 kB sector          written by the confirmed application
 *   0x02400  slot A, 59 kB                         written by the bootloader
 *   0x11000  slot B, 59 kB                         written by the bootloader
 *   0x1FC00  one unused sector
 * Code that erases or programs flash runs from RAM (the SDK's ...FromRAM calls), so the bootloader and the application can write any sector of the bank
 * except the one a running update is not allowed to touch: the bootloader's own sectors, which no code here ever erases or programs. Nothing touches NONMAIN.
 * There is no second bank and no hardware bank swap: the slots are two address ranges and the image is linked for the slot it lives in.
 */
#ifndef UU_H
#define UU_H
#include <stdint.h>

/* Signed build (-DUU_SIGNED): the bootloader needs 12 kB, so the log moves to 0x03000, slot A to 0x03400 and slot B to 0x11800, 57 kB each.
 * What the host sends is the program padded to 8 bytes, then an LMS signature (RFC 8554, HSS with one level) of UU_SIG_LEN bytes; length and image_crc
 * cover both. The signature is over 16 bytes (UU_SIG_MAGIC, version, address the image is linked for, program length, little endian) and the program. */
#ifdef UU_SIGNED
#define UU_BL_SIZE      0x00003000U
#define UU_META_BASE    0x00003000U
#define UU_SLOT_A       0x00003400U
#define UU_SLOT_B       0x00011800U
#define UU_SLOT_SIZE    0x0000E400U
#define UU_SIG_LEN      2512U         /* tree height 10, W=4 */
#define UU_SIG_MAGIC    0x47495355U   /* "USIG" */
#else
#define UU_BL_SIZE      0x00002000U
#define UU_META_BASE    0x00002000U   /* confirm log, one sector, 16-byte records, written by the application only */
#define UU_SLOT_A       0x00002400U
#define UU_SLOT_B       0x00011000U
#define UU_SLOT_SIZE    0x0000EC00U
#endif
#define UU_BL_BASE      0x00000000U
#define UU_META_SIZE    0x00000400U
#define UU_HDR_SIZE     0x00000400U   /* first sector of a slot: header at +0x00, trial word at +0x40 */
#define UU_TRIAL_OFS    0x00000040U
#define UU_IMG_OFS      0x00000400U   /* image (vector table first) starts here */
#define UU_MAX_IMAGE    (UU_SLOT_SIZE - UU_IMG_OFS)

#define UU_HDR_MAGIC    0x55524C46U   /* "FLRU" little endian */
#define UU_TRIAL_MAGIC  0x4C495254U   /* "TRIL" */
#define UU_CONF_MAGIC   0x4D464E43U   /* "CNFM" */

typedef struct {              /* 64 bytes, programmed as eight 8-byte words after the image has checked out (the CRC word goes last) */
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

/* RAM hand-over at the top of RAM (both linker files stop RAM 64 bytes short of its end) */
#define UU_BOOTINFO_ADDR 0x20207FC0U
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
#ifdef UU_SIGNED
    uint32_t sig_cycles;   /* part of bl_cycles spent on the signature check */
#endif
} uu_bootinfo_t;
#define UU_BOOTINFO ((volatile uu_bootinfo_t*)UU_BOOTINFO_ADDR)

/* host link */
#define UU_SOF 0xA5U
#endif
