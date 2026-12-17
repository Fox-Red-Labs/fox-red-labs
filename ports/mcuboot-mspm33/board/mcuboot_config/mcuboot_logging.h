/* Only errors and warnings reach the console, and only their format text (no arguments): keeps the bootloader small. */
#ifndef MCUBOOT_LOGGING_H
#define MCUBOOT_LOGGING_H
extern void bl_puts(const char *s);
#define MCUBOOT_LOG_ERR(fmt, ...) bl_puts("BL err: " fmt "\r\n")
#define MCUBOOT_LOG_WRN(fmt, ...) bl_puts("BL wrn: " fmt "\r\n")
#define MCUBOOT_LOG_INF(...)
#define MCUBOOT_LOG_DBG(...)
#define MCUBOOT_LOG_MODULE_DECLARE(...)
#define MCUBOOT_LOG_MODULE_REGISTER(...)
#endif
