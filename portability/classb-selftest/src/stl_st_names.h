/* The names a user of ST's Class B library (X-CUBE-CLASSB) calls, as thin wrappers over the portable tests, so code written
 * for it compiles. Names were read in public code derived from that library (see NAME-MAP.md); ST's own source was not read.
 * ClassBTestStatus values here are this library's own. */
#ifndef STL_ST_NAMES_H
#define STL_ST_NAMES_H
#include "stl.h"
typedef stl_status_t ClassBTestStatus;
#define TEST_RUNNING STL_RUNNING
#define TEST_OK STL_PASS
#define TEST_FAILURE STL_FAIL
#define CTRL_FLOW_ERROR STL_CTRL_FLOW_ERROR
extern stl_wdg_marker_t stl_wdg_marker;
ClassBTestStatus STL_StartUpCPUTest(void);
ClassBTestStatus STL_RunTimeCPUTest(void);
ClassBTestStatus STL_FullRamMarchC(void);          /* the configured RAM test area */
ClassBTestStatus STL_TranspMarchC(void);           /* next chunk of the configured area, in place */
void             STL_FlashCrc32Init(void);
ClassBTestStatus STL_crc32Run(void);               /* one slice */
ClassBTestStatus STL_MainClockTest(void);
ClassBTestStatus STL_WDGSelfTest(void);
ClassBTestStatus STL_CheckStack(void);
#endif
