/* RunCPM host layer for the LP-AM243 (R5F core 0, bare metal): console on UART0, the CP/M drives in a RAM disk.
 * This is the board's own "abstraction_*.h", in the place of abstraction_posix.h: upstream's main.c includes the posix one,
 * whose include guard (ABSTRACT_H) is taken here first, so upstream's files are used as shipped (build.sh passes -include).
 * Modelled on abstraction_posix.h: same function names, same return codes, same directory-search rules, but files live in ramdisk.h.
 * Host paths are "<drive letter>/<user hex digit>/<NAME.EXT>", as upstream builds them ("A/0/ZEXDOC.COM"). */
#ifndef ABSTRACT_H
#define ABSTRACT_H

#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <ctype.h>
#include <time.h>
#include <stdbool.h>
#include "globals.h"

/* No PUN: and LST: devices (they would need stream files); the BDOS calls still return. */
#undef USE_PUN
#undef USE_LST

#define HostOS 0x08

/* board hooks implemented in board/main.c */
extern void am243_putch(uint8 ch);
extern int am243_kbhit(void);
extern uint8 am243_getch(void);
extern uint32_t am243_millis(void);
extern uint32_t am243_port_in(uint32_t port);
extern void am243_port_out(uint32_t port, uint32_t value);
#define millis() am243_millis()

#include "ramdisk.h"

/* Called by board/main.c before runcpm_main(): drive A with user area 0, and the embedded files */
void am243_disk_init(void) { rd_make_drive('A'); }
int am243_disk_add(const char *name, const unsigned char *data, unsigned size) {
    int f = rd_create(name, 1);
    return (f < 0 || rd_write(f, 0, data, size) != (long)size) ? -1 : 0;
}
unsigned am243_disk_free_chunks(void) { return rd_chunks_free(); }

/* Memory abstraction functions */
/*===============================================================================*/
static uint16 _RamLoad(uint8 *fname, uint16 address, uint16 maxsize) {
    int f = rd_find((const char *)fname);
    if (f < 0) return 0;
    long l = rd_size(f);
    if (maxsize && l > maxsize) l = maxsize;
    if (l > 0x10000 - address) l = 0x10000 - address;
    return (uint16)rd_read(f, 0, _RamSysAddr(address), l);
}

/* Filesystem (disk) abstraction functions */
/*===============================================================================*/
#define FOLDERCHAR '/'
#define FILEBASE ""

typedef struct {
    uint8 dr;
    uint8 fn[8];
    uint8 tp[3];
    uint8 ex, s1, s2, rc;
    uint8 al[16];
    uint8 cr, r0, r1, r2;
} CPM_FCB;

typedef struct {
    uint8 dr;
    uint8 fn[8];
    uint8 tp[3];
    uint8 ex, s1, s2, rc;
    uint8 al[16];
} CPM_DIRENTRY;

static uint8 _sys_exists(uint8 *fname) { return rd_exists((const char *)fname); }

static int _sys_select(uint8 *disk) { return rd_drive_exists(disk[0]); }

static long _sys_filesize(uint8 *fname) {
    int f = rd_find((const char *)fname);
    return f < 0 ? -1 : rd_size(f);
}

static int _sys_openfile(uint8 *fname) { return rd_find((const char *)fname) >= 0; }

static int _sys_makefile(uint8 *fname) { /* create if missing, keep the contents if there */
    return rd_create((const char *)fname, 0) >= 0;
}

static int _sys_deletefile(uint8 *fname) { return rd_remove((const char *)fname) == 0; }

static int _sys_renamefile(uint8 *fname, uint8 *nname) { return rd_rename((const char *)fname, (const char *)nname) == 0; }

static uint8 _sys_readseq(uint8 *fname, long fpos) {
    uint8 dmabuf[128];
    int f = rd_find((const char *)fname);
    if (f < 0) return 0x10;
    if (fpos > rd_size(f)) return 0x01;
    memset(dmabuf, 0x1a, sizeof dmabuf);
    long n = rd_read(f, fpos, dmabuf, 128);
    if (n) memcpy(_RamSysAddr(dmaAddr), dmabuf, 128);
    return n ? 0x00 : 0x01;
}

static uint8 _sys_writeseq(uint8 *fname, long fpos) {
    int f = rd_find((const char *)fname);
    if (f < 0) return 0x10;
    return rd_write(f, fpos, _RamSysAddr(dmaAddr), 128) == 128 ? 0x00 : 0x02;
}

static uint8 _sys_readrand(uint8 *fname, long fpos) {
    uint8 dmabuf[128];
    int f = rd_find((const char *)fname);
    if (f < 0) return 0x10;
    long size = rd_size(f);
    if (fpos <= size) {
        memset(dmabuf, 0x1a, sizeof dmabuf);
        long n = rd_read(f, fpos, dmabuf, 128);
        if (n) memcpy(_RamSysAddr(dmaAddr), dmabuf, 128);
        return n ? 0x00 : 0x01;
    }
    if (fpos >= 65536L * 128) return 0x06; /* seek past 8MB (largest file size in CP/M) */
    long ext = 16384 * ((size / 16384) + ((size % 16384) ? 1 : 0)); /* size rounded up to a whole logical extent */
    return fpos < ext ? 0x01 : 0x04;
}

static uint8 _sys_writerand(uint8 *fname, long fpos) {
    int f = rd_find((const char *)fname);
    if (f < 0) return 0x10;
    return rd_write(f, fpos, _RamSysAddr(dmaAddr), 128) == 128 ? 0x00 : 0x06;
}

static uint8 _Truncate(char *fn, uint8 rc) {
    int f = rd_find(fn);
    return (f >= 0 && rd_truncate(f, (long)rc * 128) == 0) ? 0x00 : 0xff;
}

static void _MakeUserDir(void) { rd_make_user(cDrive + 'A', toupper(tohex(userCode))); }

static uint8 _sys_makedisk(uint8 drive) {
    if (drive < 1 || drive > 16) return 0xff;
    return rd_make_drive(drive + '@') ? 0x00 : 0xfe;
}

static int dirPos;
static char findNextDirName[128]; /* the host path of the entry found last (disk.h builds the directory entry from it) */
static uint16 fileRecords = 0;
static uint16 fileExtents = 0;
static uint16 fileExtentsUsed = 0;
static uint16 firstFreeAllocBlock;

static uint8 _findnext(uint8 isdir) {
    uint8 result = 0xff;
    int i;
    uint32 bytes;

    if (allExtents && fileRecords) {
        /* _SearchFirst was called with '?' in the FCB's EX field: return the next extent of the file found last */
        _mockupDirEntry(1);
        result = 0;
    } else {
        char dr = (char)filename[0];
        char us = allUsers ? '?' : (char)filename[2];
        for (i = dirPos; i < RD_MAXFILES; ++i) {
            ++dirPos;
            const char *path = rd_slot_name(i);
            if (!path) continue;
            if (path[0] != dr || path[1] != '/' || path[3] != '/' || (us != '?' && path[2] != us)) continue;
            strncpy(findNextDirName, path, sizeof(findNextDirName) - 1);
            findNextDirName[sizeof(findNextDirName) - 1] = 0;
            char *shortName = findNextDirName;
            _HostnameToFCBname((uint8 *)shortName, fcbname);
            if (match(fcbname, pattern) && isxdigit((uint8)shortName[2]) &&
                (isupper((uint8)shortName[2]) || isdigit((uint8)shortName[2]))) {
                if (allUsers) currFindUser = isdigit((uint8)shortName[2]) ? shortName[2] - '0' : shortName[2] - 'A' + 10;
                if (isdir) {
                    /* round the size up to whole blocks, then count 128-byte records and 16K extents for _mockupDirEntry */
                    bytes = (uint32)rd_size(i);
                    if (bytes & (BlkSZ - 1)) bytes = (bytes & ~(BlkSZ - 1)) + BlkSZ;
                    fileRecords = bytes / BlkSZ;
                    fileExtents = fileRecords / BlkEX + ((fileRecords & (BlkEX - 1)) ? 1 : 0);
                    fileExtentsUsed = 0;
                    firstFreeAllocBlock = firstBlockAfterDir;
                    _mockupDirEntry(1);
                } else {
                    fileRecords = 0;
                    fileExtents = 0;
                    fileExtentsUsed = 0;
                    firstFreeAllocBlock = firstBlockAfterDir;
                }
                _RamWrite(tmpFCB, filename[0] - '@');
                _HostnameToFCB(tmpFCB, (uint8 *)shortName);
                result = 0x00;
                break;
            }
        }
    }
    return (result);
}

static uint8 _findfirst(uint8 isdir) {
    dirPos = 0;
    _HostnameToFCBname(filename, pattern);
    fileRecords = 0;
    fileExtents = 0;
    fileExtentsUsed = 0;
    return (_findnext(isdir));
}

static uint8 _findnextallusers(uint8 isdir) { return _findnext(isdir); }

static uint8 _findfirstallusers(uint8 isdir) {
    dirPos = 0;
    strcpy((char *)pattern, "???????????");
    fileRecords = 0;
    fileExtents = 0;
    fileExtentsUsed = 0;
    return (_findnextallusers(isdir));
}

/* Hardware abstraction functions: I/O ports a CP/M program may read (the board's clock) */
/*===============================================================================*/
static void _HardwareInit(void) {}

static void _HardwareOut(const uint32 Port, const uint32 Value) { am243_port_out(Port, Value); }

static uint32 _HardwareIn(const uint32 Port) { return am243_port_in(Port); }

/* Console abstraction functions */
/*===============================================================================*/
static void _console_init(void) {}
static void _console_reset(void) {}
static int _kbhit(void) { return am243_kbhit(); }
static uint8 _getch(void) { return am243_getch(); }
static void _putch(uint8 ch) { am243_putch(ch); }
static uint8 _getche(void) {
    uint8 ch = _getch();
    _putch(ch);
    return ch;
}
static void _clrscr(void) {}

#endif
