/* OpenBLT configuration for the LP-MSPM0G5187: UART (XCP on RS232) on the debug probe's serial port, polling, no interrupts, no watchdog, no seed and key. */
#ifndef BLT_CONF_H
#define BLT_CONF_H

/* CPU: 80 MHz from the system PLL (SysConfig). The crystal setting is not used by this port. */
#define BOOT_CPU_XTAL_SPEED_KHZ          (40000)
#define BOOT_CPU_SYSTEM_SPEED_KHZ        (80000)
#define BOOT_CPU_BYTE_ORDER_MOTOROLA     (0)
#define BOOT_CPU_USER_PROGRAM_START_HOOK (0)

/* Communication: XCP on RS232 over UC0 (PA10 TX, PA11 RX), 115200 baud: the fastest rate LibOpenBLT's serial driver offers. Must equal bl.syscfg. */
#define BOOT_COM_RS232_ENABLE            (1)
#define BOOT_COM_RS232_BAUDRATE          (115200)
#define BOOT_COM_RS232_CHANNEL_INDEX     (0)

/* Backdoor: after a reset the bootloader waits this long for a connect command from the host, then starts the user program if its checksum is valid. */
#ifndef BOOT_BACKDOOR_ENTRY_TIMEOUT_MS
#define BOOT_BACKDOOR_ENTRY_TIMEOUT_MS   (1000)
#endif
#define BOOT_BACKDOOR_HOOKS_ENABLE       (0)

/* Non-volatile memory: the 128 kB main flash, in 1 kB sectors. The bootloader's own sectors are not in flash_layout.c (written by build.sh), so they cannot be erased. */
#define BOOT_NVM_HOOKS_ENABLE            (0)
#define BOOT_NVM_SIZE_KB                 (128)
#define BOOT_NVM_CHECKSUM_HOOKS_ENABLE   (0)

#define BOOT_COP_HOOKS_ENABLE            (0)
#define BOOT_EVENTS_ENABLE               (0)
#define BOOT_XCP_SEED_KEY_ENABLE         (0)

#endif /* BLT_CONF_H */
