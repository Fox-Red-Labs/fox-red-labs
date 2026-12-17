/*
    Board file of the TI LP-MSPM0G5187 LaunchPad development kit for the
    ChibiOS port. Written for this port. Licensed under the Apache License,
    Version 2.0.
*/

#ifndef BOARD_H
#define BOARD_H

#define BOARD_NAME                  "TI LP-MSPM0G5187 LaunchPad"

/* The green LED is PA24, active high. */
#define LINE_LED_GREEN              PAL_LINE(IOPORT1, 24U)

#ifdef __cplusplus
extern "C" {
#endif
  void boardInit(void);
#ifdef __cplusplus
}
#endif

#endif /* BOARD_H */
