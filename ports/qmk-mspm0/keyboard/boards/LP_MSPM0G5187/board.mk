# Board files of the TI LP-MSPM0G5187. SysConfig's generated clock, pin and USB set-up (ti_msp_dl_config.c) and DriverLib are linked in.
# MSPM0_SDK comes from the environment (build.sh requires it; SDK 2.11.00.07 was used).

BOARDSRC = $(BOARD_PATH)/boards/$(BOARD)/board.c \
           $(BOARD_PATH)/boards/$(BOARD)/ti_msp_dl_config.c

BOARDINC = $(BOARD_PATH)/boards/$(BOARD)

LDFLAGS += $(MSPM0_SDK)/source/ti/driverlib/lib/gcc/m0p/mspm0g518x/driverlib.a
