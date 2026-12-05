/* SPDX-License-Identifier: BSD-3-Clause
 * Copyright (c) 2026 Fox Red Labs. All rights reserved. BSD-3-Clause.
 * Host preview: runs the engine and writes raw frames (count * 3 bytes each, the pixels after gamma, brightness and
 * cap) to stdout. host/gif.py turns them into animated GIFs.
 *   preview <count> <fps> <seconds> <warp> [command line]...
 * Each command is one engine text line, applied in order before the first frame (for example "mode candy" "bright 100").
 * warp speeds the engine's clock (and wall clock) by that factor, for the schedule preview. */
#include <stdio.h>
#include <stdlib.h>
#include "../hl.h"

int main(int argc, char **argv)
{
    if (argc < 5) { fprintf(stderr, "usage: preview count fps seconds warp [cmd]...\n"); return 2; }
    unsigned count = (unsigned)atoi(argv[1]), fps = (unsigned)atoi(argv[2]), secs = (unsigned)atoi(argv[3]), warp = (unsigned)atoi(argv[4]);
    static hl_t h;
    char reply[256];
    hl_init(&h, count);
    for (int i = 5; i < argc; i++)
        if (hl_command(&h, argv[i], reply, sizeof reply) != 0) { fprintf(stderr, "bad command: %s -> %s", argv[i], reply); return 2; }
    for (unsigned f = 0; f < fps * secs; f++) {
        hl_render(&h, (uint32_t)((uint64_t)f * 1000u * warp / fps));
        fwrite(h.px, 3, count, stdout);
    }
    return 0;
}
