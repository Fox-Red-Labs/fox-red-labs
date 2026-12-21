/*
 * SPDX-License-Identifier: BSD-3-Clause
 * Copyright (c) 2026, rupolom
 */
/*
 * subg_diag: trace points that are empty here, so the image carries no trace code. A build
 * that wants them can define SUBG_DIAG_HEADER, for example -DSUBG_DIAG_HEADER='"my_trace.h"',
 * to a header of its own that defines the macros below.
 *
 *   SUBG_DIAG(s), SUBG_DIAG_X(s, a), SUBG_DIAG_XX(s, a, b)   a progress line
 *   SUBG_DIAG_FAIL(s, a, b)                                   a failure that would otherwise spin
 *   SUBG_DIAG_INIT_EARLY/LATE(), SUBG_DIAG_MONITOR()          start-up and monitor hooks
 *   SUBG_DIAG_HALT(s, a, b)                                   stop here
 *   SUBG_DIAG_LOOP_PASS()                                     once per pass of the main loop
 *   SUBG_DIAG_CLI(argc, argv)                                 extra `subgble` words: a value
 *                                                             of 0 or more is the otError to
 *                                                             return, -1 means not handled
 */
#ifndef SUBG_DIAG_H
#define SUBG_DIAG_H

#include <stdint.h>

#ifdef SUBG_DIAG_HEADER
#include SUBG_DIAG_HEADER
#else
#define SUBG_DIAG_INIT_EARLY() ((void)0)
#define SUBG_DIAG_INIT_LATE() ((void)0)
#define SUBG_DIAG(s) ((void)0)
#define SUBG_DIAG_X(s, a) ((void)0)
#define SUBG_DIAG_XX(s, a, b) ((void)0)
#define SUBG_DIAG_MONITOR() ((void)0)
#define SUBG_DIAG_HALT(s, a, b) ((void)0)
#define SUBG_DIAG_FAIL(s, a, b) ((void)0)
#define SUBG_DIAG_LOOP_PASS() ((void)0)
#define SUBG_DIAG_CLI(argc, argv) (-1)
#endif

#endif /* SUBG_DIAG_H */
