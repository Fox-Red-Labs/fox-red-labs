// SPDX-License-Identifier: BSD-3-Clause
// Host test for components/ti_mmwave_tracker/tracker_core.h. Run: tests/run_tests.sh
// Usage: test_core <data dir>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>
#include "../components/ti_mmwave_tracker/tracker_core.h"

using namespace ti_mmwave;
typedef std::vector<uint8_t> Bytes;

static int g_fail = 0, g_pass = 0;
#define CHECK(name, cond, ...)                                      \
  do {                                                              \
    if (cond) {                                                     \
      g_pass++;                                                     \
      printf("PASS %s\n", name);                                    \
    } else {                                                        \
      g_fail++;                                                     \
      printf("FAIL %s: ", name);                                    \
      printf(__VA_ARGS__);                                          \
      printf("\n");                                                 \
    }                                                               \
  } while (0)

// xorshift, seeded: the same bytes every run
static uint64_t rs = 0x9E3779B97F4A7C15ull;
static uint32_t rnd() {
  rs ^= rs << 13; rs ^= rs >> 7; rs ^= rs << 17;
  return (uint32_t) (rs >> 11);
}

static Bytes read_file(const std::string &p) {
  Bytes b;
  FILE *f = fopen(p.c_str(), "rb");
  if (!f) { printf("cannot open %s\n", p.c_str()); exit(2); }
  uint8_t buf[4096];
  size_t n;
  while ((n = fread(buf, 1, sizeof buf, f)) > 0) b.insert(b.end(), buf, buf + n);
  fclose(f);
  return b;
}

static std::vector<std::string> read_lines(const std::string &p) {
  Bytes b = read_file(p);
  std::vector<std::string> v;
  std::string cur;
  for (size_t i = 0; i < b.size(); i++) {
    if (b[i] == '\n') { v.push_back(cur); cur.clear(); } else cur += (char) b[i];
  }
  return v;
}

static std::string line_of(const Frame &f) {
  char t[64];
  snprintf(t, sizeof t, "%u,%u", (unsigned) f.number, (unsigned) f.count);
  std::string s = t;
  for (int i = 0; i < f.stored; i++) {
    snprintf(t, sizeof t, ",%u,%.3f,%.3f", (unsigned) f.targets[i].id, f.targets[i].x, f.targets[i].y);
    s += t;
  }
  return s;
}

// feed in chunks of `chunk` bytes; collect one line per completed frame
static std::vector<std::string> run(Parser &p, const Bytes &b, size_t chunk) {
  std::vector<std::string> out;
  for (size_t i = 0; i < b.size(); i += chunk) {
    size_t e = i + chunk < b.size() ? i + chunk : b.size();
    for (size_t j = i; j < e; j++)
      if (p.feed(b[j])) out.push_back(line_of(p.frame()));
  }
  return out;
}

// ---- frame builders ----------------------------------------------------------------------------------------------
static void p32(Bytes &b, uint32_t v) { for (int i = 0; i < 4; i++) b.push_back((v >> (8 * i)) & 255); }
static void pf(Bytes &b, float f) { uint32_t u; memcpy(&u, &f, 4); p32(b, u); }
static void track(Bytes &b, uint32_t id, float x, float y, float z = 0.f) {
  p32(b, id); pf(b, x); pf(b, y); pf(b, z);
  for (int i = 0; i < 6; i++) pf(b, 0.f);  // vel xyz, acc xyz
  for (int i = 0; i < 16; i++) pf(b, 0.f);  // covariance
  pf(b, 0.f); pf(b, 0.9f);                  // g, confidence
}
struct T { uint32_t id; float x, y; };
// padfill and extra_pad: the bytes between the last TLV and totalPacketLen (the SDK sends them uncleared)
static Bytes mkframe(uint32_t n, const std::vector<T> &ts, bool with_points = true, uint8_t padfill = 0, size_t extra_pad = 0) {
  Bytes tl;
  if (with_points) { p32(tl, 1); p32(tl, 32); for (int i = 0; i < 8; i++) pf(tl, (float) i); }
  if (!ts.empty()) {
    p32(tl, 308); p32(tl, (uint32_t) ts.size() * 112);
    for (size_t i = 0; i < ts.size(); i++) track(tl, ts[i].id, ts[i].x, ts[i].y);
  }
  uint32_t total = 40 + (uint32_t) tl.size();
  total += (32 - total % 32) % 32;
  total += (uint32_t) extra_pad;
  Bytes b = {2, 1, 4, 3, 6, 5, 8, 7};
  p32(b, 0x05040001); p32(b, total); p32(b, 0xA6432); p32(b, n); p32(b, 0); p32(b, 8);
  p32(b, (with_points ? 1 : 0) + (ts.empty() ? 0 : 1)); p32(b, 0xFFFFFFFF);
  b.insert(b.end(), tl.begin(), tl.end());
  b.resize(40 + tl.size());
  for (size_t i = b.size(); i < total; i++) b.push_back(padfill ? (uint8_t) (padfill ^ (i * 37)) | 0x10 : 0);  // never 0x02
  return b;
}
static void set32(Bytes &b, size_t off, uint32_t v) { for (int i = 0; i < 4; i++) b[off + i] = (v >> (8 * i)) & 255; }
static std::string num(unsigned n) { char t[16]; snprintf(t, sizeof t, "%u", n); return t; }

// ---- tests -------------------------------------------------------------------------------------------------------
static void test_replay(const std::string &dir, const char *name) {
  Bytes b = read_file(dir + "/" + name + ".bin");
  std::vector<std::string> want = read_lines(dir + "/" + name + ".csv");
  size_t chunks[3] = {1, 7, b.size()};
  for (int c = 0; c < 3; c++) {
    Parser p;
    std::vector<std::string> got = run(p, b, chunks[c]);
    size_t bad = 0;
    for (size_t i = 0; i < got.size() && i < want.size(); i++) bad += got[i] != want[i];
    std::string nm = std::string("replay ") + name + " chunk " + num((unsigned) chunks[c]);
    CHECK(nm.c_str(), got.size() == want.size() && bad == 0 && p.stats().frames_ok == want.size() &&
                          p.stats().dropped_torn == 0 && p.stats().dropped_bad_length == 0,
          "frames %zu of %zu, %zu lines differ", got.size(), want.size(), bad);
    if (c == 0) printf("INFO %s: %zu of %zu frames parsed (%.1f percent), %zu bytes\n", name, got.size(), want.size(),
                       100.0 * got.size() / want.size(), b.size());
  }
}

static void test_torn(const std::string &dir) {
  // split the replay into frames, cut 20 of them at a random byte, concatenate
  Bytes b = read_file(dir + "/walk-v1-tracks.bin");
  std::vector<std::string> want = read_lines(dir + "/walk-v1-tracks.csv");
  Bytes out;
  std::vector<std::string> keep;
  size_t i = 0, k = 0, cuts = 0, short_cuts = 0;
  while (i + 40 <= b.size()) {
    uint32_t total = rd_u32(&b[i + 12]);
    bool cut = (k % 16) == 5;
    if (cut) {
      size_t keepn = 1 + rnd() % (total - 1);
      out.insert(out.end(), b.begin() + i, b.begin() + i + keepn);
      cuts++;
      if (keepn < 8) short_cuts++;
    } else {
      out.insert(out.end(), b.begin() + i, b.begin() + i + total);
      keep.push_back(want[k]);
    }
    i += total;
    k++;
  }
  Parser p;
  std::vector<std::string> got = run(p, out, 5);
  CHECK("torn frames dropped, the rest parsed, every cut counted as torn or bad length",
        got == keep && got.size() == want.size() - cuts && p.stats().dropped_torn + p.stats().dropped_bad_length == cuts - short_cuts,
        "got %zu want %zu (cuts %zu)", got.size(), keep.size(), cuts);
  printf("INFO torn: %zu frames cut (%zu of them to under 8 bytes), %zu parsed of %zu, dropped_torn=%u dropped_bad_length=%u\n", cuts, short_cuts, got.size(), want.size(),
         (unsigned) p.stats().dropped_torn, (unsigned) p.stats().dropped_bad_length);
}

static void test_garbage() {
  Bytes g;
  while (g.size() < 65536) g.push_back((uint8_t) rnd());
  // make sure no accidental magic word
  for (size_t i = 0; i + 8 <= g.size(); i++)
    if (!memcmp(&g[i], "\x02\x01\x04\x03\x06\x05\x08\x07", 8)) g[i] ^= 0xFF;
  Parser p;
  std::vector<std::string> got = run(p, g, 64);
  CHECK("garbage without magic: no frames", got.empty() && p.stats().frames_ok == 0, "%zu frames", got.size());
  // garbage between good frames
  Bytes s;
  std::vector<std::string> want;
  for (uint32_t n = 0; n < 50; n++) {
    Bytes junk;
    for (unsigned j = 0; j < rnd() % 300; j++) junk.push_back(((uint8_t) rnd()) | 0x10);  // 0x10 set: never the 2 of a magic word
    s.insert(s.end(), junk.begin(), junk.end());
    Bytes f = mkframe(n, {{1, 0.5f, 1.5f}, {2, -1.f, 2.f}});
    s.insert(s.end(), f.begin(), f.end());
    want.push_back(line_of([&] { Parser q; Frame r{}; for (size_t a = 0; a < f.size(); a++) if (q.feed(f[a])) r = q.frame(); return r; }()));
  }
  Parser q;
  got = run(q, s, 13);
  CHECK("garbage between 50 good frames: all 50 parsed", got == want, "%zu of 50", got.size());
}

static void test_bad_lengths() {
  Bytes good = mkframe(100, {{3, 1.f, 2.f}});
  std::vector<Bytes> bads;
  { Bytes f = mkframe(1, {{1, 1.f, 1.f}}); set32(f, 12, 39); bads.push_back(f); }       // total below 40
  { Bytes f = mkframe(2, {{1, 1.f, 1.f}}); set32(f, 12, 70000); bads.push_back(f); }    // total above 65536
  { Bytes f = mkframe(3, {{1, 1.f, 1.f}}); set32(f, 12, 0xFFFFFFFFu); bads.push_back(f); }
  { Bytes f = mkframe(4, {{1, 1.f, 1.f}}); set32(f, 40 + 4, 9999); bads.push_back(f); } // TLV 1 longer than the frame
  { Bytes f = mkframe(5, {{1, 1.f, 1.f}}); set32(f, 40 + 8 + 32 + 4, 0xFFFFFFFFu); bads.push_back(f); }  // TLV 308 length
  for (size_t i = 0; i < bads.size(); i++) {
    Bytes s = bads[i];
    s.insert(s.end(), good.begin(), good.end());
    Parser p;
    std::vector<std::string> got = run(p, s, 1);
    std::string nm = "bad length case " + num((unsigned) i) + ": next good frame parsed";
    CHECK(nm.c_str(), got.size() >= 1 && got.back() == "100,1,3,1.000,2.000" && p.stats().dropped_bad_length >= 1,
          "%zu frames, last '%s'", got.size(), got.empty() ? "" : got.back().c_str());
  }
  // a TLV 308 whose length is not a multiple of 112: parsed, one track, stat counted
  Bytes f = mkframe(6, {{1, 1.f, 1.f}}, false);
  set32(f, 44, 112 + 20);
  f.resize(f.size() + 32, 0);
  set32(f, 12, (uint32_t) f.size());
  Parser p;
  std::vector<std::string> got = run(p, f, 3);
  CHECK("308 length not a multiple of 112: one track, stat counted", got.size() == 1 && got[0] == "6,1,1,1.000,1.000" && p.stats().bad_track_size == 1,
        "%zu frames", got.size());
}

static void test_truncated() {
  Bytes f = mkframe(7, {{1, 1.f, 1.f}});
  int reported = 0;
  for (size_t cut = 0; cut < f.size(); cut++) {
    Parser p;
    for (size_t i = 0; i < cut; i++) reported += p.feed(f[i]);
  }
  CHECK("every truncation of a frame (0 to len-1 bytes): nothing reported", reported == 0, "%d reported", reported);
}

static void test_overflow_and_nonfinite() {
  std::vector<T> ts;
  for (uint32_t i = 0; i < 12; i++) ts.push_back({12 - i, (float) i, 1.f});
  Parser p;
  Bytes f = mkframe(8, ts);
  Frame r{};
  for (size_t i = 0; i < f.size(); i++) if (p.feed(f[i])) r = p.frame();
  bool sorted = true;
  for (int i = 1; i < r.stored; i++) sorted &= r.targets[i - 1].id <= r.targets[i].id;
  CHECK("12 targets, limit 8: count 12, 8 stored sorted, 4 overflow", r.count == 12 && r.stored == TI_MMWAVE_MAX_TARGETS && sorted && p.stats().overflow_targets == 4,
        "count %u stored %u", (unsigned) r.count, (unsigned) r.stored);
  Bytes g = mkframe(9, {{1, 1.f, 1.f}, {2, NAN, 1.f}, {3, 2.f, INFINITY}});
  Parser q;
  r = Frame{};
  for (size_t i = 0; i < g.size(); i++) if (q.feed(g[i])) r = q.frame();
  CHECK("NaN and inf targets skipped, not counted", r.count == 1 && r.stored == 1 && q.stats().nonfinite_targets == 2, "count %u", (unsigned) r.count);
  Bytes e = mkframe(10, {}, false);  // header only, no TLV
  Parser z;
  std::vector<std::string> got = run(z, e, 1);
  CHECK("frame with no TLV at all: reported with 0 targets", got.size() == 1 && got[0] == "10,0", "%zu", got.size());
}

static void test_fuzz() {
  // mutate good frames and random-insert magic words; the checks are "no crash, no sanitizer report"
  Bytes base = mkframe(11, {{1, 1.f, 1.f}, {2, 2.f, 2.f}});
  Parser p;
  uint64_t fed = 0;
  for (int round = 0; round < 20000; round++) {
    Bytes f = base;
    for (int m = 0; m < 1 + (int) (rnd() % 4); m++) f[rnd() % f.size()] = (uint8_t) rnd();
    if (rnd() % 4 == 0) f.resize(rnd() % f.size());
    if (rnd() % 8 == 0) { static const uint8_t M[8] = {2, 1, 4, 3, 6, 5, 8, 7}; f.insert(f.begin() + rnd() % (f.size() + 1), M, M + 8); }
    for (size_t i = 0; i < f.size(); i++) { p.feed(f[i]); fed++; }
  }
  CHECK("fuzz: 20000 mutated frames, no crash", true, "");
  printf("INFO fuzz: %llu bytes fed, frames_ok=%u torn=%u bad_length=%u\n", (unsigned long long) fed, (unsigned) p.stats().frames_ok,
         (unsigned) p.stats().dropped_torn, (unsigned) p.stats().dropped_bad_length);
}

static void test_zones() {
  Zone z = {-1.f, 1.f, 1.f, 3.f, 5000, false, false, 0};
  Frame in{}, out{};
  in.stored = 1; in.count = 1; in.targets[0].x = 0.f; in.targets[0].y = 2.f;
  out.stored = 1; out.count = 1; out.targets[0].x = 2.f; out.targets[0].y = 2.f;
  CHECK("zone: empty at start", !zone_tick(z, 0), "");
  CHECK("zone: target inside lights it", zone_on_frame(z, in, 1000), "");
  CHECK("zone: target outside, hold not over: still lit", zone_on_frame(z, out, 5999) , "");
  CHECK("zone: hold over: clear", !zone_on_frame(z, out, 6000), "");
  CHECK("zone: lit again", zone_on_frame(z, in, 7000), "");
  CHECK("zone: edge counts as inside", (in.targets[0].x = 1.f, zone_contains(z, in.targets[0])), "");
  Frame none{};
  zone_on_frame(z, in, 0xFFFFFFF0u);  // millis() wrap: seen just before the wrap, now 0x20 later
  CHECK("zone: wrap-around, hold not over", zone_tick(z, 0x10u + 0x10u), "");
  CHECK("zone: wrap-around, hold over", !zone_on_frame(z, none, 0x10u + 6000u), "");
}

// ---- fixes found in review: padding, numTLVs, 2D tracks, id order, skipped bytes, stream loss -----------------------
static void test_padding() {
  // D1: every padding length from 0 to 40 bytes, filled with non-zero bytes, in 3 chunk sizes: the frame is reported
  size_t bad = 0, total_cases = 0;
  for (size_t pad = 0; pad <= 40; pad++) {
    for (size_t chunk = 1; chunk <= 64; chunk *= 8) {
      Bytes f = mkframe(500 + (uint32_t) pad, {{4, 1.f, 2.f}, {9, -1.f, 3.f}}, true, 0xA5, pad);
      Bytes s = f;
      Bytes g = mkframe(900, {{1, 0.f, 1.f}});
      s.insert(s.end(), g.begin(), g.end());
      Parser p;
      std::vector<std::string> got = run(p, s, chunk);
      total_cases++;
      std::string want = "" + num(500 + (unsigned) pad) + ",2,4,1.000,2.000,9,-1.000,3.000";
      if (got.size() != 2 || got[0] != want || got[1] != "900,1,1,0.000,1.000" || p.stats().dropped_bad_length != 0) bad++;
    }
  }
  char m[96];
  snprintf(m, sizeof m, "non-zero padding of 0 to 40 bytes: frame and the next one parsed (%zu cases)", total_cases);
  CHECK(m, bad == 0, "%zu of %zu cases failed", bad, total_cases);
  // 8 or more padding bytes that look like a huge TLV header (type 0xFFFFFFFF, length 0xFFFFFFFF)
  Bytes f = mkframe(600, {{2, 1.f, 1.f}}, false, 0, 32);
  for (size_t i = f.size() - 32; i < f.size(); i++) f[i] = 0xFF;
  Parser p;
  std::vector<std::string> got = run(p, f, 5);
  CHECK("padding that reads as a TLV header (all 0xFF): frame reported", got.size() == 1 && got[0] == "600,1,2,1.000,1.000" && p.stats().dropped_bad_length == 0,
        "%zu frames", got.size());
  // numTLVs says 1: a second TLV in the frame is padding by the header's own count
  Bytes h = mkframe(601, {{2, 1.f, 1.f}});  // TLV 1 then TLV 308, header says 2
  set32(h, 32, 1);                           // numTLVs field is at offset 32
  Parser q;
  got = run(q, h, 1);
  CHECK("numTLVs 1 of 2 TLVs: only the first is read, frame reported with 0 targets", got.size() == 1 && got[0] == "601,0", "%zu frames, '%s'", got.size(), got.empty() ? "" : got[0].c_str());
}

static void test_2d_tracks() {
  // D2: a 2D tracker build sends 72 bytes per track in TLV 308; the TLV is dropped whole and counted
  Bytes tl;
  p32(tl, 308); p32(tl, 3 * 72);
  for (int i = 0; i < 3 * 72 / 4; i++) pf(tl, 1.5f);
  Bytes b = {2, 1, 4, 3, 6, 5, 8, 7};
  uint32_t total = 40 + (uint32_t) tl.size();
  total += (32 - total % 32) % 32;
  p32(b, 0x05040001); p32(b, total); p32(b, 0xA6432); p32(b, 77); p32(b, 0); p32(b, 0); p32(b, 1); p32(b, 0xFFFFFFFF);
  b.insert(b.end(), tl.begin(), tl.end());
  b.resize(total, 0);
  Bytes g = mkframe(78, {{5, 1.f, 1.f}});
  b.insert(b.end(), g.begin(), g.end());
  Parser p;
  std::vector<std::string> got = run(p, b, 3);
  CHECK("72-byte (2D build) TLV 308: dropped, counted, frame reported with 0 targets, next frame fine",
        got.size() == 2 && got[0] == "77,0" && got[1] == "78,1,5,1.000,1.000" && p.stats().tracks_2d_dropped == 1 && p.stats().bad_track_size == 0,
        "%zu frames, 2d=%u", got.size(), (unsigned) p.stats().tracks_2d_dropped);
}

static void test_lowest_ids() {
  // D4: 12 targets with ids in stream order 40, 3, 25, ... and 8 slots: the slots hold the 8 lowest ids, sorted
  const uint32_t ids[12] = {40, 3, 25, 11, 90, 7, 1, 60, 2, 33, 5, 18};
  std::vector<T> ts;
  for (int i = 0; i < 12; i++) ts.push_back({ids[i], (float) i, 1.f});
  Bytes f = mkframe(700, ts);
  Parser p;
  Frame r{};
  for (size_t i = 0; i < f.size(); i++) if (p.feed(f[i])) r = p.frame();
  const uint32_t want[8] = {1, 2, 3, 5, 7, 11, 18, 25};
  bool ok = r.stored == 8 && r.count == 12;
  for (int i = 0; i < 8 && ok; i++) ok = r.targets[i].id == want[i];
  CHECK("12 targets, 8 slots: slots hold the 8 lowest ids in order, count 12, 4 not stored", ok && p.stats().overflow_targets == 4,
        "stored %u first id %u overflow %u", (unsigned) r.stored, (unsigned) r.targets[0].id, (unsigned) p.stats().overflow_targets);
}

static void test_bytes_skipped() {
  // D6: bytes_skipped counts every byte read outside a good frame: junk before a magic word, the bytes of a frame
  // dropped for a bad length, the bytes of a torn frame
  Bytes s;
  for (int i = 0; i < 100; i++) s.push_back(0x10 | (uint8_t) (i & 0x0F));  // 100 junk bytes, never a 2
  Bytes bad = mkframe(1, {{1, 1.f, 1.f}});
  set32(bad, 12, 39);  // total below 40: dropped when the 40-byte header is complete
  s.insert(s.end(), bad.begin(), bad.begin() + 40);
  for (int i = 0; i < 60; i++) s.push_back(0x20 | (uint8_t) (i & 0x0F));  // 60 more junk bytes
  Bytes good = mkframe(2, {{1, 1.f, 1.f}});
  s.insert(s.end(), good.begin(), good.end());
  Parser p;
  std::vector<std::string> got = run(p, s, 1);
  CHECK("bytes_skipped after a bad-length drop: 100 junk + 40 header + 60 junk = 200", got.size() == 1 && p.stats().bytes_skipped == 200 && p.stats().dropped_bad_length == 1,
        "frames %zu skipped %u", got.size(), (unsigned) p.stats().bytes_skipped);
  // torn frame: 100 bytes of a good frame, then a complete good frame
  Bytes t = mkframe(3, {{1, 1.f, 1.f}});
  Bytes u = mkframe(4, {{1, 1.f, 1.f}});
  Bytes s2(t.begin(), t.begin() + 100);
  s2.insert(s2.end(), u.begin(), u.end());
  Parser q;
  got = run(q, s2, 7);
  CHECK("bytes_skipped after a torn frame: its 100 bytes", got.size() == 1 && q.stats().bytes_skipped == 100 && q.stats().dropped_torn == 1,
        "frames %zu skipped %u", got.size(), (unsigned) q.stats().bytes_skipped);
}

static void test_stream_watch() {
  // D3: fake clock. Frames at 0 and 1000 ms, timeout 5000 ms: lost once at the first tick past 6000 ms, not again,
  // and a new frame ends the loss; a second stop is a second event
  StreamWatch w;
  watch_start(w, 5000, 0);
  Zone z = {-1.f, 1.f, 1.f, 3.f, 60000, false, false, 0};
  Frame in{};
  in.stored = 1; in.count = 1; in.targets[0].x = 0.f; in.targets[0].y = 2.f;
  watch_on_frame(w, 0);
  zone_on_frame(z, in, 0);
  watch_on_frame(w, 1000);
  zone_on_frame(z, in, 1000);
  CHECK("stream watch: no loss at 6000 ms (5000 ms after the last frame)", !watch_tick(w, 6000) && w.lost_events == 0, "");
  CHECK("stream watch: zone still lit inside its 60 s hold", zone_tick(z, 6000), "");
  CHECK("stream watch: lost at 6001 ms, once", watch_tick(w, 6001) && w.lost && w.lost_events == 1, "");
  CHECK("stream watch: not counted again on the next tick", !watch_tick(w, 6500) && w.lost_events == 1, "");
  zone_clear(z);
  CHECK("stream loss clears a zone before its hold ends", !zone_tick(z, 6501), "");
  watch_on_frame(w, 7000);
  CHECK("stream watch: a frame ends the loss", !w.lost && !watch_tick(w, 7500), "");
  CHECK("stream watch: second stop is a second event", watch_tick(w, 12001) && w.lost_events == 2, "");
  // wrap-around of millis() and a start with no frame at all
  StreamWatch v;
  watch_start(v, 5000, 0xFFFFFF00u);
  CHECK("stream watch: wrap-around, no loss yet", !watch_tick(v, 0x00000100u + 4000u), "");
  CHECK("stream watch: no frame since start counts as lost after the timeout", watch_tick(v, 0x00000100u + 5000u) && v.lost_events == 1, "");
}

// Independent reference walk of a real capture: plain code, not the parser. Frames start at a magic word, have a
// totalPacketLen of 384 and a numTLVs of 16 or less, and their TLVs must fit inside it.
struct RefFrame { uint32_t number, ntlv, pad; std::vector<uint32_t> types; };
static std::vector<RefFrame> ref_walk(const Bytes &b) {
  std::vector<RefFrame> out;
  static const uint8_t M[8] = {2, 1, 4, 3, 6, 5, 8, 7};
  for (size_t i = 0; i + 40 <= b.size(); i++) {
    if (memcmp(&b[i], M, 8)) continue;
    uint32_t total = rd_u32(&b[i + 12]), ntlv = rd_u32(&b[i + 32]);
    if (total != 384 || ntlv > 16 || i + total > b.size()) continue;
    bool torn = false;  // another magic word inside the frame: the stream lost bytes there, the frame is not complete
    for (size_t k = i + 1; k + 8 <= i + total && !torn; k++) torn = !memcmp(&b[k], M, 8);
    if (torn) continue;
    RefFrame f; f.number = rd_u32(&b[i + 20]); f.ntlv = ntlv;
    size_t p = i + 40; bool ok = true;
    for (uint32_t k = 0; k < ntlv && ok; k++) {
      if (p + 8 > i + total) { ok = false; break; }
      uint32_t t = rd_u32(&b[p]), l = rd_u32(&b[p + 4]);
      if (p + 8 + l > i + total) { ok = false; break; }
      f.types.push_back(t); p += 8 + l;
    }
    if (!ok) continue;
    f.pad = (uint32_t) (i + total - p);
    out.push_back(f);
  }
  return out;
}

static void test_real_capture(const std::string &dir) {
  // A real wire capture: the shipped Motion and Presence demo of the IWRL6432BOOST (iwrl6432boost/captures/
  // 2026-10-10-shipped-uart-60s.bin, 60 s at 115,200 baud). It starts with a fragment, then complete frames.
  Bytes b = read_file(dir + "/real-shipped-uart-60s.bin");
  std::vector<RefFrame> ref = ref_walk(b);
  std::vector<uint32_t> seen;
  size_t with308 = 0, minpad = 999, maxpad = 0;
  for (size_t i = 0; i < ref.size(); i++) {
    for (size_t k = 0; k < ref[i].types.size(); k++) {
      bool have = false;
      for (size_t m = 0; m < seen.size(); m++) have |= seen[m] == ref[i].types[k];
      if (!have) seen.push_back(ref[i].types[k]);
      if (ref[i].types[k] == 308) with308++;
    }
    if (ref[i].pad < minpad) minpad = ref[i].pad;
    if (ref[i].pad > maxpad) maxpad = ref[i].pad;
  }
  size_t chunks[3] = {1, 7, b.size()};
  bool all_ok = true;
  size_t extra_first = 0;
  Stats st{};
  for (int c = 0; c < 3; c++) {
    Parser p;
    std::vector<uint32_t> nums;
    size_t reported = 0;
    for (size_t i = 0; i < b.size(); i += chunks[c]) {
      size_t e = i + chunks[c] < b.size() ? i + chunks[c] : b.size();
      for (size_t j = i; j < e; j++)
        if (p.feed(b[j])) { nums.push_back(p.frame().number); reported++; }
    }
    // every reference frame must be reported, in order; anything else reported is the capture's opening fragment
    size_t r = 0;
    for (size_t i = 0; i < nums.size() && r < ref.size(); i++) if (nums[i] == ref[r].number) r++;
    all_ok &= (r == ref.size());
    extra_first = reported - r;
    st = p.stats();
  }
  char m[160];
  snprintf(m, sizeof m, "real capture: all %zu complete frames reported, in order, fed 1, 7 and all bytes at a time", ref.size());
  CHECK(m, all_ok && ref.size() > 200, "%zu reference frames", ref.size());
  printf("INFO real capture: %zu bytes, %zu complete frames, %zu other frames reported, parser counted dropped_torn=%u dropped_bad_length=%u (the opening fragment and one frame torn by lost bytes), padding %zu to %zu bytes per frame\n",
         b.size(), ref.size(), extra_first, (unsigned) st.dropped_torn, (unsigned) st.dropped_bad_length, minpad, maxpad);
  printf("INFO real capture: TLV types present:");
  for (size_t m2 = 0; m2 < seen.size(); m2++) printf(" %u", (unsigned) seen[m2]);
  printf("; TLV 308 present: %s (%zu occurrences)\n", with308 ? "yes" : "no", with308);
}

int main(int argc, char **argv) {
  setvbuf(stdout, NULL, _IOLBF, 0);
  std::string dir = argc > 1 ? argv[1] : "tests/data";
  printf("MAX_TARGETS=%d sizeof(Parser)=%zu sizeof(Frame)=%zu\n", TI_MMWAVE_MAX_TARGETS, sizeof(Parser), sizeof(Frame));
  test_replay(dir, "walk-v1-tracks");
  test_replay(dir, "walk-v2-tracks");
  test_torn(dir);
  test_garbage();
  test_bad_lengths();
  test_truncated();
  test_overflow_and_nonfinite();
  test_fuzz();
  test_zones();
  test_padding();
  test_2d_tracks();
  test_lowest_ids();
  test_bytes_skipped();
  test_stream_watch();
  test_real_capture(dir);
  printf("SUMMARY pass=%d fail=%d\n", g_pass, g_fail);
  return g_fail ? 1 : 0;
}
