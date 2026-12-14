/* March C- (van de Goor): up (w0); up (r0,w1); up (r1,w0); down (r0,w1); down (r1,w0); down (r0).
 * Finds stuck-at, transition, address decoder and the usual coupling faults. Written once; included twice: against real memory in
 * stl_ram.c (RD, WR are volatile accesses) and against a faulty memory model in the host test. */
#ifndef MARCH_RD
#error define MARCH_RD(i) and MARCH_WR(i, v) before including
#endif
static int march_c_range(uint32_t n) {
  uint32_t i; const uint32_t z = 0u, o = 0xFFFFFFFFu;
  for (i = 0; i < n; i++) MARCH_WR(i, z);
  for (i = 0; i < n; i++) { if (MARCH_RD(i) != z) return 0; MARCH_WR(i, o); }
  for (i = 0; i < n; i++) { if (MARCH_RD(i) != o) return 0; MARCH_WR(i, z); }
  for (i = n; i-- > 0;)   { if (MARCH_RD(i) != z) return 0; MARCH_WR(i, o); }
  for (i = n; i-- > 0;)   { if (MARCH_RD(i) != o) return 0; MARCH_WR(i, z); }
  for (i = n; i-- > 0;)   { if (MARCH_RD(i) != z) return 0; }
  return 1;
}
