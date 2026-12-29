// SPDX-License-Identifier: BSD-3-Clause
// Feed a byte file to the component's parser and print one line a frame: number,count[,id,x,y,z,vx,vy]...
// Built and run by compare_live.py.
#include <stdio.h>
#include "../components/ti_mmwave_tracker/tracker_core.h"

int main(int argc, char **argv) {
  FILE *f = argc > 1 ? fopen(argv[1], "rb") : NULL;
  if (!f) return 2;
  static ti_mmwave::Parser p;
  int c;
  while ((c = fgetc(f)) != EOF) {
    if (!p.feed((uint8_t) c)) continue;
    const ti_mmwave::Frame &fr = p.frame();
    printf("%u,%u", (unsigned) fr.number, (unsigned) fr.count);
    for (int i = 0; i < fr.stored; i++) {
      const ti_mmwave::Target &t = fr.targets[i];
      printf(",%u,%.3f,%.3f,%.3f,%.3f,%.3f", (unsigned) t.id, t.x, t.y, t.z, t.vx, t.vy);
    }
    printf("\n");
  }
  const ti_mmwave::Stats &s = p.stats();
  fprintf(stderr, "torn=%u bad_length=%u bad_track_size=%u tracks_2d=%u\n", (unsigned) s.dropped_torn,
          (unsigned) s.dropped_bad_length, (unsigned) s.bad_track_size, (unsigned) s.tracks_2d_dropped);
  return 0;
}
