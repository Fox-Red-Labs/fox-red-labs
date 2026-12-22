#!/bin/bash
# The size ladder's rungs: `rungs.sh <name>` prints the Unity -D options for that rung (one line).
case "$1" in
  default)          echo "" ;;                                   # Unity's own defaults: float on, double off, 64-bit off (a 32-bit chip), setjmp on, details on
  no-float)         echo "-DUNITY_EXCLUDE_FLOAT" ;;              # also drops double
  no-float-print)   echo "-DUNITY_EXCLUDE_FLOAT_PRINT" ;;       # float asserts stay; failures print no float values
  double)           echo "-DUNITY_INCLUDE_DOUBLE" ;;
  int64)            echo "-DUNITY_SUPPORT_64" ;;
  no-setjmp)        echo "-DUNITY_EXCLUDE_SETJMP_H" ;;           # the configuration guide calls it UNITY_EXCLUDE_SETJMP; the code tests this name
  no-details)       echo "-DUNITY_EXCLUDE_DETAILS" ;;
  printf)           echo "-DUNITY_INCLUDE_PRINT_FORMATTED" ;;
  exec-time)        echo "-DUNITY_INCLUDE_EXEC_TIME" ;;
  float-print-only) echo "-DUNITY_EXCLUDE_FLOAT_PRINT -DUNITY_EXCLUDE_DETAILS" ;;
  float-print-double) echo "-DUNITY_EXCLUDE_FLOAT_PRINT -DUNITY_INCLUDE_DOUBLE -DUNITY_EXCLUDE_DETAILS" ;;
  setjmp-guide) echo "-DUNITY_EXCLUDE_FLOAT -DUNITY_EXCLUDE_DETAILS -DUNITY_EXCLUDE_SETJMP" ;;
  lean)             echo "-DUNITY_EXCLUDE_FLOAT -DUNITY_EXCLUDE_DETAILS" ;;
  lean-no-setjmp)   echo "-DUNITY_EXCLUDE_FLOAT -DUNITY_EXCLUDE_DETAILS -DUNITY_EXCLUDE_SETJMP_H" ;;
  *) echo "unknown rung $1" >&2; exit 2 ;;
esac
