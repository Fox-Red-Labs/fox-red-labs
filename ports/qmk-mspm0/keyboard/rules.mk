# QMK keyboard for the TI LP-MSPM0G5187 LaunchPad development kit.
# Raw HID gives the host script an echo and a counter read-out; the deferred executor types the test string by itself.
RAW_ENABLE = yes
DEFERRED_EXEC_ENABLE = yes
DEBUG_MATRIX_SCAN_RATE_ENABLE = yes
# FRL_EEPROM=wl (make argument) keeps the EEPROM in the data flash through wear_leveling_mspm0.c; the default is QMK's transient (RAM) driver.
ifeq ($(strip $(FRL_EEPROM)),wl)
    EEPROM_DRIVER = wear_leveling
    WEAR_LEVELING_DRIVER = custom
    SRC += wear_leveling_mspm0.c
    OPT_DEFS += -DFRL_EEPROM_WL
else
    EEPROM_DRIVER = transient
    WEAR_LEVELING_DRIVER = none
endif
LTO_ENABLE = no
