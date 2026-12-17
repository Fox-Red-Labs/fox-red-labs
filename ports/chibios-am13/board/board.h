/*
    Board file of the TI LP-AM13E230 LaunchPad development kit for the
    ChibiOS port. Written for this port. Licensed under the Apache License,
    Version 2.0.
*/

#ifndef BOARD_H
#define BOARD_H

#define BOARD_NAME                  "TI LP-AM13E230 LaunchPad"

/* LED4 (red) is PA5, active high. */
#define LINE_LED4                   PAL_LINE(IOPORT1, 5U)

#ifdef __cplusplus
extern "C" {
#endif
  void boardInit(void);
#ifdef __cplusplus
}
#endif

#endif /* BOARD_H */
