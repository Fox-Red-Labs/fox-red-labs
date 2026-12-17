// SPDX-License-Identifier: BSD-3-Clause
// Parser core for the target list (people tracker) that TI's IWRL6432 demo images send over the application UART.
// No ESPHome, no STL, no allocation: it compiles with any C++11 compiler and is tested on the host.
//
// Stream: magic word 02 01 04 03 06 05 08 07, a 40-byte header (version, totalPacketLen, platform, frameNumber,
// timeCpuCycles, numDetectedObj, numTLVs, subFrameNumber; little endian), then TLVs (u32 type, u32 length, payload).
// TLV 308 is the target list: 112 bytes per track = u32 id, 9 floats (pos x y z, vel x y z, acc x y z), 16 floats of
// error covariance, float g, float confidence. Layout as read from mmWave L SDK 05.05.04.02 by
// iwrl6432boost/live/radar_live.py in this repository. Other TLVs are skipped by length.
//
// Streaming idea (state machine, one byte at a time) follows am13e230/radar-parser/tlv_parser.c in this repository;
// this file is a new implementation with a target-list decoder, torn-frame detection and stats.
//
// Robustness rules:
//  * The magic word is watched in every state. If it appears before the current frame has ended, that frame was torn:
//    it is dropped and a new header starts at once.
//  * A total length under 40 or over 65536, or a TLV length longer than what is left of the frame, drops the frame
//    and the scan for the next magic word goes on from the next byte.
//  * A frame is reported only when all totalPacketLen bytes have arrived. A truncated frame is never reported.
//  * numTLVs from the header says how many TLVs to read. After the last one, whatever is left up to totalPacketLen is
//    padding and is ignored, whatever its bytes are (the SDK sends a 32-byte padding array it does not clear).
//  * A TLV 308 whose length is a multiple of 72 and not of 112 comes from a 2D tracker build (72 bytes per track). That
//    layout is not parsed: the TLV is dropped, counted in tracks_2d_dropped, and the frame is reported with no targets.
//  * With more targets than slots, the slots hold the targets with the lowest ids; the others only add to the count.
//  * Floats that are not finite are skipped (the target is not counted).
#pragma once
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#ifndef TI_MMWAVE_MAX_TARGETS
#define TI_MMWAVE_MAX_TARGETS 8
#endif

namespace ti_mmwave {

static const uint32_t TLV_TARGET_LIST = 308;
static const uint32_t TRACK_BYTES = 112;
static const uint32_t TRACK_BYTES_2D = 72;  // GTRACK 2D build; not parsed, see above
static const uint32_t HEADER_BYTES = 40;
static const uint32_t MAX_FRAME_BYTES = 65536;

struct Target {
  uint32_t id;
  float x, y, z;     // m, radar frame: x right, y forward
  float vx, vy, vz;  // m/s
  float conf;
  float distance() const { return sqrtf(x * x + y * y + z * z); }
};

struct Frame {
  uint32_t number;       // frame counter from the header
  uint32_t count;        // valid targets in the frame (can exceed MAX)
  uint8_t stored;        // targets kept in `targets`, sorted by id
  Target targets[TI_MMWAVE_MAX_TARGETS];
};

struct Stats {
  uint32_t frames_ok;
  uint32_t dropped_torn;        // magic word seen inside a frame
  uint32_t dropped_bad_length;  // header or TLV length out of range
  uint32_t bad_track_size;      // TLV 308 length not a multiple of 112 (and not of 72)
  uint32_t tracks_2d_dropped;   // TLV 308 with a 72-byte-per-track length (2D build): dropped whole
  uint32_t nonfinite_targets;
  uint32_t overflow_targets;    // valid targets not stored because all slots held lower ids
  uint32_t bytes_skipped;       // bytes read outside a good frame: before a magic word, and in dropped or torn frames
};

static inline uint32_t rd_u32(const uint8_t *b) {
  return (uint32_t) b[0] | (uint32_t) b[1] << 8 | (uint32_t) b[2] << 16 | (uint32_t) b[3] << 24;
}
static inline float rd_f32(const uint8_t *b) {
  uint32_t u = rd_u32(b);
  float f;
  memcpy(&f, &u, 4);
  return f;
}

class Parser {
 public:
  Parser() { reset(); }
  void reset() {
    memset(this, 0, sizeof *this);
    st_ = SYNC;
  }
  const Frame &frame() const { return frame_; }
  const Stats &stats() const { return stats_; }

  // Feed one byte. Returns true when this byte completed a frame; read it with frame() before the next feed.
  bool feed(uint8_t b) {
    // running magic matcher (the magic word has no self-overlap, so a mismatch restarts at 1 only on 0x02)
    if (b == magic_(mm_)) {
      mm_++;
    } else {
      mm_ = (b == 2) ? 1 : 0;
    }
    if (mm_ == 8) {
      mm_ = 0;
      if (st_ != SYNC) {
        stats_.dropped_torn++;
        stats_.bytes_skipped += fbytes_ - 7;  // the torn frame's bytes; the 7 before this one belong to the new magic
      } else if (skipped_ >= 7) {
        stats_.bytes_skipped += skipped_ - 7;  // the 7 magic bytes before this one are not "skipped"
      }
      skipped_ = 0;
      fbytes_ = 8;
      hdr_[0] = 2; hdr_[1] = 1; hdr_[2] = 4; hdr_[3] = 3; hdr_[4] = 6; hdr_[5] = 5; hdr_[6] = 8; hdr_[7] = 7;
      hn_ = 8;
      st_ = HDR;
      return false;
    }
    switch (st_) {
      case SYNC:
        skipped_++;
        return false;
      case HDR:
        fbytes_++;
        hdr_[hn_++] = b;
        if (hn_ < HEADER_BYTES) return false;
        return header_done_();
      case TLVH:
        fbytes_++;
        left_--;
        th_[thn_++] = b;
        if (thn_ < 8) return false;  // cannot be the end of the frame: TLVH is entered only with 8 or more bytes left
        return tlv_header_done_();
      case PAYLOAD:
        fbytes_++;
        left_--;
        if (track_ok_) track_byte_(b);
        if (++tgot_ < tlen_) return false;
        if (track_ok_ && tlen_ % TRACK_BYTES) stats_.bad_track_size++;
        return next_tlv_();
      case PAD:
        fbytes_++;
        left_--;
        return left_ == 0 ? finish_() : false;
    }
    return false;
  }

 private:
  enum State : uint8_t { SYNC, HDR, TLVH, PAYLOAD, PAD };
  static uint8_t magic_(uint8_t i) {
    static const uint8_t M[8] = {2, 1, 4, 3, 6, 5, 8, 7};
    return M[i];
  }

  bool header_done_() {
    uint32_t total = rd_u32(hdr_ + 12);
    if (total < HEADER_BYTES || total > MAX_FRAME_BYTES) {
      drop_();
      return false;
    }
    memset(&frame_, 0, sizeof frame_);
    frame_.number = rd_u32(hdr_ + 20);
    ntlv_hdr_ = rd_u32(hdr_ + 32);
    ntlv_seen_ = 0;
    left_ = total - HEADER_BYTES;
    thn_ = 0;
    if (left_ == 0) return finish_();
    st_ = (ntlv_hdr_ > 0 && left_ >= 8) ? TLVH : PAD;
    return false;
  }

  // A frame with a bad length is dropped: the bytes read for it count as skipped and the scan for a magic word resumes.
  void drop_() {
    stats_.dropped_bad_length++;
    stats_.bytes_skipped += fbytes_;
    skipped_ = 0;
    st_ = SYNC;
  }

  bool tlv_header_done_() {
    ttype_ = rd_u32(th_);
    tlen_ = rd_u32(th_ + 4);
    tgot_ = 0;
    if (tlen_ > left_) {
      drop_();
      return false;
    }
    rn_ = 0;
    track_ok_ = false;
    if (ttype_ == TLV_TARGET_LIST) {
      if (tlen_ % TRACK_BYTES == 0) {
        track_ok_ = true;
      } else if (tlen_ % TRACK_BYTES_2D == 0) {
        stats_.tracks_2d_dropped++;  // 2D build: skipped by length like any other TLV
      } else {
        track_ok_ = true;  // odd length: whole 112-byte records are read, the rest is ignored
      }
    }
    if (tlen_ == 0) return next_tlv_();
    st_ = PAYLOAD;
    return false;
  }

  // A TLV has ended: another header follows only if the header promised more TLVs and 8 or more bytes remain;
  // everything else up to totalPacketLen is padding.
  bool next_tlv_() {
    ntlv_seen_++;
    if (left_ == 0) return finish_();
    thn_ = 0;
    st_ = (ntlv_seen_ < ntlv_hdr_ && left_ >= 8) ? TLVH : PAD;
    return false;
  }

  void track_byte_(uint8_t b) {
    rec_[rn_++] = b;
    if (rn_ < TRACK_BYTES) return;
    rn_ = 0;
    Target t;
    t.id = rd_u32(rec_);
    t.x = rd_f32(rec_ + 4);
    t.y = rd_f32(rec_ + 8);
    t.z = rd_f32(rec_ + 12);
    t.vx = rd_f32(rec_ + 16);
    t.vy = rd_f32(rec_ + 20);
    t.vz = rd_f32(rec_ + 24);
    t.conf = rd_f32(rec_ + 108);
    if (!isfinite(t.x) || !isfinite(t.y) || !isfinite(t.z) || !isfinite(t.vx) || !isfinite(t.vy) || !isfinite(t.vz)) {
      stats_.nonfinite_targets++;
      return;
    }
    if (!isfinite(t.conf)) t.conf = 0.f;
    frame_.count++;
    uint8_t i;
    if (frame_.stored >= TI_MMWAVE_MAX_TARGETS) {
      // all slots taken: keep the lowest ids. The new target replaces the highest stored id if its own id is lower.
      stats_.overflow_targets++;
      if (t.id >= frame_.targets[TI_MMWAVE_MAX_TARGETS - 1].id) return;
      i = TI_MMWAVE_MAX_TARGETS - 1;
    } else {
      i = frame_.stored++;
    }
    // insertion sort by id so a slot keeps the same person from frame to frame while ids persist
    while (i > 0 && frame_.targets[i - 1].id > t.id) {
      frame_.targets[i] = frame_.targets[i - 1];
      i--;
    }
    frame_.targets[i] = t;
  }

  bool finish_() {
    // all bytes of the frame have arrived
    stats_.frames_ok++;
    st_ = SYNC;
    return true;
  }

  Frame frame_;
  Stats stats_;
  uint8_t st_;
  uint8_t mm_;
  uint8_t hdr_[HEADER_BYTES];
  uint8_t hn_;
  uint8_t th_[8];
  uint8_t thn_;
  uint8_t rec_[TRACK_BYTES];
  uint8_t rn_;
  bool track_ok_;
  uint32_t left_, ttype_, tlen_, tgot_, ntlv_hdr_, ntlv_seen_, skipped_, fbytes_;
};

// ---- zones -----------------------------------------------------------------------------------------------------
// A rectangle on the floor plan (x right, y forward, metres). Occupied while a target is inside, and for hold_ms
// after the last frame that had one. Time is passed in by the caller (millis(); wrap-around safe), so tests need no sleep.
struct Zone {
  float x_min, x_max, y_min, y_max;
  uint32_t hold_ms;
  bool occupied;
  bool seen;
  uint32_t last_seen_ms;
};

static inline bool zone_contains(const Zone &z, const Target &t) {
  return t.x >= z.x_min && t.x <= z.x_max && t.y >= z.y_min && t.y <= z.y_max;
}

// Call on a timer too (or each loop): clears the zone once hold_ms has passed without a target in it.
static inline bool zone_tick(Zone &z, uint32_t now_ms) {
  if (z.occupied && (uint32_t) (now_ms - z.last_seen_ms) >= z.hold_ms) z.occupied = false;
  return z.occupied;
}

// Call once per parsed frame. Returns the new occupied state.
static inline bool zone_on_frame(Zone &z, const Frame &f, uint32_t now_ms) {
  for (uint8_t i = 0; i < f.stored; i++) {
    if (zone_contains(z, f.targets[i])) {
      z.seen = true;
      z.last_seen_ms = now_ms;
      z.occupied = true;
      return true;
    }
  }
  return zone_tick(z, now_ms);
}

// ---- stream watch ----------------------------------------------------------------------------------------------
// Says "the radar stopped" when no frame has been reported for timeout_ms. Time is passed in (millis(); wrap-around
// safe). Counts each loss once; the next frame ends it. The caller clears its targets and zones when tick() returns true.
struct StreamWatch {
  uint32_t timeout_ms;
  uint32_t last_ms;       // time of the last frame, or of start()
  uint32_t lost_events;   // how many times the stream was declared lost
  bool lost;
};

static inline void watch_start(StreamWatch &w, uint32_t timeout_ms, uint32_t now_ms) {
  w.timeout_ms = timeout_ms;
  w.last_ms = now_ms;
  w.lost_events = 0;
  w.lost = false;
}
static inline void watch_on_frame(StreamWatch &w, uint32_t now_ms) {
  w.last_ms = now_ms;
  w.lost = false;
}
// True once, at the moment the stream is declared lost.
static inline bool watch_tick(StreamWatch &w, uint32_t now_ms) {
  if (w.lost || (uint32_t) (now_ms - w.last_ms) <= w.timeout_ms) return false;
  w.lost = true;
  w.lost_events++;
  return true;
}
// Clears a zone at once, whatever its hold time.
static inline void zone_clear(Zone &z) { z.occupied = false; }

}  // namespace ti_mmwave
