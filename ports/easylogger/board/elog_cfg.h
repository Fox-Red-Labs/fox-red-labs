/* EasyLogger configuration for the LP-MSPM0L1306 port. It is found before upstream's inc/elog_cfg.h because build.sh puts board/ first
 * on the include path; upstream's file is not edited. Every value below is upstream's default unless a -DEL_... switch on the compile line
 * changes it. The size ladder in logs/size.txt is made by turning those switches one at a time (see README, "The size ladder"):
 *   EL_LINE_BUF=n     ELOG_LINE_BUF_SIZE                    (upstream 1024)
 *   EL_NO_ASSERT      drop ELOG_ASSERT_ENABLE
 *   EL_NO_COLOR       drop ELOG_COLOR_ENABLE
 *   EL_OUT_LVL=x      ELOG_OUTPUT_LVL, compile-time level   (upstream ELOG_LVL_VERBOSE)
 *   EL_NO_FMT_DIR / EL_NO_FMT_FUNC / EL_NO_FMT_LINE   drop the file, function and line fields at compile time
 *   EL_TAG_LEN=n, EL_KW_LEN=n, EL_TAG_LVLS=n   filter sizes (upstream 30, 16, 5)
 *   EL_MODE_ASYNC / EL_MODE_BUF / (neither = direct output)   output mode; EL_RING=n sizes the ring or buffer (upstream 10 * line buffer)
 * ELOG_ASYNC_OUTPUT_USING_PTHREAD is never defined: the async mode then needs the application to call elog_async_get_line_log() itself. */
#ifndef _ELOG_CFG_H_
#define _ELOG_CFG_H_
#define ELOG_OUTPUT_ENABLE
#ifdef EL_OUT_LVL
#define ELOG_OUTPUT_LVL                          EL_OUT_LVL
#else
#define ELOG_OUTPUT_LVL                          ELOG_LVL_VERBOSE
#endif
#ifndef EL_NO_ASSERT
#define ELOG_ASSERT_ENABLE
#endif
#ifndef EL_LINE_BUF
#define EL_LINE_BUF 1024
#endif
#define ELOG_LINE_BUF_SIZE                       EL_LINE_BUF
#define ELOG_LINE_NUM_MAX_LEN                    5
#ifndef EL_TAG_LEN
#define EL_TAG_LEN 30
#endif
#define ELOG_FILTER_TAG_MAX_LEN                  EL_TAG_LEN
#ifndef EL_KW_LEN
#define EL_KW_LEN 16
#endif
#define ELOG_FILTER_KW_MAX_LEN                   EL_KW_LEN
#ifndef EL_TAG_LVLS
#define EL_TAG_LVLS 5
#endif
#define ELOG_FILTER_TAG_LVL_MAX_NUM              EL_TAG_LVLS
#define ELOG_NEWLINE_SIGN                        "\n"
#ifndef EL_NO_COLOR
#define ELOG_COLOR_ENABLE
#endif
#define ELOG_COLOR_ASSERT                        (F_MAGENTA B_NULL S_NORMAL)
#define ELOG_COLOR_ERROR                         (F_RED B_NULL S_NORMAL)
#define ELOG_COLOR_WARN                          (F_YELLOW B_NULL S_NORMAL)
#define ELOG_COLOR_INFO                          (F_CYAN B_NULL S_NORMAL)
#define ELOG_COLOR_DEBUG                         (F_GREEN B_NULL S_NORMAL)
#define ELOG_COLOR_VERBOSE                       (F_BLUE B_NULL S_NORMAL)
#ifndef EL_NO_FMT_FUNC
#define ELOG_FMT_USING_FUNC
#endif
#ifndef EL_NO_FMT_DIR
#define ELOG_FMT_USING_DIR
#endif
#ifndef EL_NO_FMT_LINE
#define ELOG_FMT_USING_LINE
#endif
#ifndef EL_RING
#define EL_RING (ELOG_LINE_BUF_SIZE * 10)
#endif
#if defined(EL_MODE_ASYNC) || defined(EL_UPSTREAM_DEFAULT)
#define ELOG_ASYNC_OUTPUT_ENABLE
#define ELOG_ASYNC_OUTPUT_LVL                    ELOG_LVL_ASSERT
#define ELOG_ASYNC_OUTPUT_BUF_SIZE               EL_RING
#define ELOG_ASYNC_LINE_OUTPUT
/* ELOG_ASYNC_OUTPUT_USING_PTHREAD: upstream defines it; there is no pthread on this chip */
#endif
#if defined(EL_MODE_BUF) || defined(EL_UPSTREAM_DEFAULT)
#define ELOG_BUF_OUTPUT_ENABLE
#define ELOG_BUF_OUTPUT_BUF_SIZE                 EL_RING
#endif
#endif /* _ELOG_CFG_H_ */
