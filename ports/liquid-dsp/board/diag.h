// Shared by diag_wrap.c and diag_main.c (VARIANT=diag).
#ifndef DIAG_H
#define DIAG_H
#include <stdint.h>
#define DG_NPRIM 16
#define DG_NLIBM 5
extern uint32_t dg_pn[DG_NPRIM], dg_pc[DG_NPRIM], dg_ln[DG_NLIBM], dg_lc[DG_NLIBM];
extern const char* const dg_pname[DG_NPRIM];
extern const char* const dg_lname[DG_NLIBM];
#endif
