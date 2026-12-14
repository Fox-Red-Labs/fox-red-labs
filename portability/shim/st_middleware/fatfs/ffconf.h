/* FatFs R0.12c configuration for the two disks of this folder (ST's Middlewares/Third_Party/FatFs/src is that release).
 * An ST project brings its own ffconf.h and the layer does not care which. This one is for the tests and for a project that has none. */
#ifndef _FFCONF
#define _FFCONF 68300
#define _FS_READONLY    0
#define _FS_MINIMIZE    0
#define _USE_STRFUNC    0
#define _USE_FIND       0
#define _USE_MKFS       1
#define _USE_FASTSEEK   0
#define _USE_LABEL      0
#define _USE_FORWARD    0
#define _CODE_PAGE      437
#define _USE_LFN        0
#define _MAX_LFN        255
#define _LFN_UNICODE    0
#define _STRF_ENCODE    3
#define _FS_RPATH       0
#define _VOLUMES        2
#define _STR_VOLUME_ID  0
#define _VOLUME_STRS    "RAM","SD"
#define _MULTI_PARTITION 0
#define _MIN_SS         512
#define _MAX_SS         512
#define _USE_TRIM       0
#define _FS_NOFSINFO    0
#define _FS_TINY        1
#define _FS_EXFAT       0
#define _FS_NORTC       1
#define _NORTC_MON      12
#define _NORTC_MDAY     8
#define _NORTC_YEAR     2026
#define _FS_LOCK        0
#define _FS_REENTRANT   0
#define _FS_TIMEOUT     1000
#define _SYNC_t         HANDLE
/* the two switches ST's ff_gen_drv.h reads */
#define _USE_WRITE      1
#define _USE_IOCTL      1
#endif
