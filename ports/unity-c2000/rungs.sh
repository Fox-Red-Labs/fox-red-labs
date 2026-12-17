#!/bin/bash
# The build rungs: `rungs.sh <name>` prints a sed program that edits a copy of board/unity_config.h for that rung (nothing for "default").
# The default rung is the recommended file as it stands; each other rung changes one setting to see what breaks.
case "$1" in
  default)        echo "" ;;
  auto-widths)    echo "/^#define UNITY_INT_WIDTH/d;/^#define UNITY_LONG_WIDTH/d;/^#define UNITY_POINTER_WIDTH/d" ;;   # Unity guesses the widths from limits.h and stdint.h
  int-width-32)   echo "s/^#define UNITY_INT_WIDTH .*/#define UNITY_INT_WIDTH 32/" ;;                                  # wrong on purpose
  long-width-64)  echo "s/^#define UNITY_LONG_WIDTH .*/#define UNITY_LONG_WIDTH 64/" ;;
  ptr-width-16)   echo "s/^#define UNITY_POINTER_WIDTH .*/#define UNITY_POINTER_WIDTH 16/" ;;
  no-64)          echo "/^#define UNITY_SUPPORT_64/d" ;;
  no-double)      echo "/^#define UNITY_INCLUDE_DOUBLE/d" ;;
  double-float)   echo "s/^#define UNITY_INCLUDE_DOUBLE.*/#define UNITY_INCLUDE_DOUBLE\n#define UNITY_DOUBLE_TYPE float/" ;;     # a 32-bit double, as under --abi=coffabi
  *) echo "unknown rung $1" >&2; exit 2 ;;
esac
