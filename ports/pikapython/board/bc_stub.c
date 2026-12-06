/* Bytecode-only build: PikaParser.c is not linked. The VM and the file loader still name pika_lines2Bytes; it cannot succeed here. */
#include "PikaObj.h"
#include "PikaVM.h"
#include "PikaParser.h"
PIKA_RES pika_lines2Bytes(ByteCodeFrame* bf, char* py_lines)
{
    (void)bf; (void)py_lines;
    return PIKA_RES_ERR_SYNTAX_ERROR;
}
