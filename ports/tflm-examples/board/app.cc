// TFLM example models behind one small command protocol, shared by the board image and the Mac reference (-DHOST).
// Models: hello_world (float and int8 sine), micro_speech (audio preprocessor on 30 ms of 16-bit audio, then the keyword model),
// and with -DAPP_PERSON the person-detection model. The host sends an input, the target runs ONE Invoke() and returns the
// output and the cycles Invoke() took. The Mac build runs this same file with the same TFLM sources and reference kernels.
// Frame to the target: A5 cmd len_lo len_hi payload ck_lo ck_hi (ck = 16-bit sum of cmd, len bytes and payload).
// Frame back:          5A status len_lo len_hi payload ck_lo ck_hi (same sum over status, len bytes and payload).
#include <stdint.h>
#include <string.h>
#include <new>
#include "tensorflow/lite/micro/micro_interpreter.h"
#include "tensorflow/lite/micro/micro_mutable_op_resolver.h"
#ifdef APP_PERSON
#include "tensorflow/lite/micro/models/person_detect_model_data.h"
#else
#include "tensorflow/lite/micro/examples/hello_world/models/hello_world_float_model_data.h"
#include "tensorflow/lite/micro/examples/hello_world/models/hello_world_int8_model_data.h"
#include "tensorflow/lite/micro/examples/micro_speech/models/audio_preprocessor_int8_model_data.h"
#include "tensorflow/lite/micro/examples/micro_speech/models/micro_speech_quantized_model_data.h"
#endif

extern "C" {
int io_rx(void);                 // next byte, or -1 at the end of input (Mac only)
void io_tx(uint8_t b);
void io_flush(void);
uint32_t io_cycles(void);        // free-running cycle counter (0 on the Mac)
}

template <size_t N> struct Arena { alignas(16) uint8_t b[N]; };
static uint8_t payload[2048];
static uint8_t sink[16];

static void put32(uint8_t* p, uint32_t v) { p[0] = v; p[1] = v >> 8; p[2] = v >> 16; p[3] = v >> 24; }
static void reply_begin(uint8_t status, uint16_t n, uint16_t* ck) {
  *ck = status + (n & 0xff) + (n >> 8);
  io_tx(0x5A); io_tx(status); io_tx(n & 0xff); io_tx(n >> 8);
}
static void reply_bytes(const uint8_t* p, uint16_t n, uint16_t* ck) { for (uint16_t i = 0; i < n; i++) { io_tx(p[i]); *ck += p[i]; } }
static void reply_end(uint16_t ck) { io_tx(ck & 0xff); io_tx(ck >> 8); io_flush(); }
static void reply(uint8_t status, const uint8_t* p, uint16_t n) { uint16_t ck; reply_begin(status, n, &ck); reply_bytes(p, n, &ck); reply_end(ck); }

#ifdef APP_PERSON
#ifndef ARENA_BYTES
#define ARENA_BYTES (112 * 1024)
#endif
#ifdef HOST
alignas(16) static uint8_t person_arena[ARENA_BYTES];
#else
alignas(16) static uint8_t person_arena[ARENA_BYTES] __attribute__((section(".tflm_arena")));
#endif
static tflite::MicroMutableOpResolver<5> person_res;
alignas(tflite::MicroInterpreter) static uint8_t person_buf[sizeof(tflite::MicroInterpreter)];
static tflite::MicroInterpreter* person;
static bool person_ready;
#else
static Arena<3072> a_hf, a_hi;
static Arena<32768> a_pre, a_sp;
static tflite::MicroMutableOpResolver<1> res_h;
static tflite::MicroMutableOpResolver<4> res_sp;
static tflite::MicroMutableOpResolver<18> res_pre;
alignas(tflite::MicroInterpreter) static uint8_t buf_hf[sizeof(tflite::MicroInterpreter)], buf_hi[sizeof(tflite::MicroInterpreter)],
    buf_pre[sizeof(tflite::MicroInterpreter)], buf_sp[sizeof(tflite::MicroInterpreter)];
static tflite::MicroInterpreter *hf, *hi, *pre, *sp;
static bool ok_hf, ok_hi, ok_pre, ok_sp;
static const unsigned FEATURE_SIZE = 40, WINDOW_SAMPLES = 480, FEATURE_COUNT = 49;

static void make_pre() {
  if (pre) pre->~MicroInterpreter();
  pre = new (buf_pre) tflite::MicroInterpreter(tflite::GetModel(g_audio_preprocessor_int8_model_data), res_pre, a_pre.b, sizeof a_pre.b);
  ok_pre = pre->AllocateTensors() == kTfLiteOk;
}
#endif

static const int INFO_LEN = 33;   // ready, arena used, arena size, model bytes, in bytes, out bytes, in scale, in zero point, out scale, out zero point
static void info_one(uint8_t* r, bool ok, tflite::MicroInterpreter* it, uint32_t arena, uint32_t model) {
  memset(r, 0, INFO_LEN);
  r[0] = ok;
  if (!ok) return;
  put32(r + 1, it->arena_used_bytes()); put32(r + 5, arena); put32(r + 9, model);
  r[13] = it->input(0)->bytes; r[14] = it->input(0)->bytes >> 8; r[15] = it->output(0)->bytes; r[16] = it->output(0)->bytes >> 8;
  memcpy(r + 17, &it->input(0)->params.scale, 4); put32(r + 21, it->input(0)->params.zero_point);
  memcpy(r + 25, &it->output(0)->params.scale, 4); put32(r + 29, it->output(0)->params.zero_point);
}

extern "C" int app_main(void) {
#ifdef APP_PERSON
  person_res.AddAveragePool2D(tflite::Register_AVERAGE_POOL_2D_INT8());
  person_res.AddConv2D(tflite::Register_CONV_2D_INT8());
  person_res.AddDepthwiseConv2D(tflite::Register_DEPTHWISE_CONV_2D_INT8());
  person_res.AddReshape();
  person_res.AddSoftmax(tflite::Register_SOFTMAX_INT8());
  person = new (person_buf) tflite::MicroInterpreter(tflite::GetModel(g_person_detect_model_data), person_res, person_arena, ARENA_BYTES);
  person_ready = person->AllocateTensors() == kTfLiteOk;
#else
  res_h.AddFullyConnected();
  res_sp.AddReshape(); res_sp.AddFullyConnected(); res_sp.AddDepthwiseConv2D(); res_sp.AddSoftmax();
  res_pre.AddReshape(); res_pre.AddCast(); res_pre.AddStridedSlice(); res_pre.AddConcatenation(); res_pre.AddMul(); res_pre.AddAdd();
  res_pre.AddDiv(); res_pre.AddMinimum(); res_pre.AddMaximum(); res_pre.AddWindow(); res_pre.AddFftAutoScale(); res_pre.AddRfft();
  res_pre.AddEnergy(); res_pre.AddFilterBank(); res_pre.AddFilterBankSquareRoot(); res_pre.AddFilterBankSpectralSubtraction();
  res_pre.AddPCAN(); res_pre.AddFilterBankLog();
  hf = new (buf_hf) tflite::MicroInterpreter(tflite::GetModel(g_hello_world_float_model_data), res_h, a_hf.b, sizeof a_hf.b);
  ok_hf = hf->AllocateTensors() == kTfLiteOk;
  hi = new (buf_hi) tflite::MicroInterpreter(tflite::GetModel(g_hello_world_int8_model_data), res_h, a_hi.b, sizeof a_hi.b);
  ok_hi = hi->AllocateTensors() == kTfLiteOk;
  sp = new (buf_sp) tflite::MicroInterpreter(tflite::GetModel(g_micro_speech_quantized_model_data), res_sp, a_sp.b, sizeof a_sp.b);
  ok_sp = sp->AllocateTensors() == kTfLiteOk;
  make_pre();
#endif
  for (;;) {
    int c;
    do { c = io_rx(); if (c < 0) return 0; } while (c != 0xA5);
    uint8_t cmd = io_rx(); uint16_t n = io_rx(); n |= (uint16_t)io_rx() << 8;
    uint16_t ck = cmd + (n & 0xff) + (n >> 8);
    bool fits = n <= sizeof payload;
#ifdef APP_PERSON
    // an image is received straight into the input tensor (9,216 bytes; no second copy in RAM)
    bool direct = (cmd == 'D' && person_ready && n == person->input(0)->bytes);
#else
    const bool direct = false;
#endif
    for (uint16_t i = 0; i < n; i++) {
      uint8_t b = io_rx(); ck += b;
#ifdef APP_PERSON
      if (direct) person->input(0)->data.int8[i] = (int8_t)b; else
#endif
      if (fits) payload[i] = b; else sink[i & 15] = b;
    }
    uint16_t rk = io_rx(); rk |= (uint16_t)io_rx() << 8;
    if (rk != ck) { reply(1, 0, 0); continue; }
    if (!fits && !direct) { reply(3, 0, 0); continue; }
    uint8_t r[160];
    if (cmd == 'C') { put32(r, io_cycles()); reply(0, r, 4); continue; }
#ifdef APP_PERSON
    if (cmd == 'I') {   // info: flavour (bit 0 CMSIS-NN kernels), then the person model: ready, arena used, arena size, model bytes, in and out bytes
      r[0] = 0
#ifdef CMSIS_NN
          | 1
#endif
          ; r[1] = 1;
      info_one(r + 2, person_ready, person, ARENA_BYTES, g_person_detect_model_data_size);
      reply(0, r, 35);
    } else if (cmd == 'D') {   // detection: one 96 x 96 int8 image in, two int8 scores out
      if (!direct) { reply(3, 0, 0); continue; }
      uint32_t t0 = io_cycles(); TfLiteStatus s = person->Invoke(); uint32_t dt = io_cycles() - t0;
      if (s != kTfLiteOk) { reply(4, 0, 0); continue; }
      uint16_t k; reply_begin(0, 4 + person->output(0)->bytes, &k); put32(r, dt); reply_bytes(r, 4, &k);
      reply_bytes((const uint8_t*)person->output(0)->data.int8, person->output(0)->bytes, &k); reply_end(k);
    } else reply(5, 0, 0);
#else
    if (cmd == 'I') {   // info: flavour (bit 0 CMSIS-NN kernels), model count, then per model: ready, arena used, arena size, model bytes, in and out bytes
      r[0] = 0
#ifdef CMSIS_NN
          | 1
#endif
          ; r[1] = 4;
      info_one(r + 2, ok_hf, hf, sizeof a_hf.b, g_hello_world_float_model_data_size);
      info_one(r + 35, ok_hi, hi, sizeof a_hi.b, g_hello_world_int8_model_data_size);
      info_one(r + 68, ok_pre, pre, sizeof a_pre.b, g_audio_preprocessor_int8_model_data_size);
      info_one(r + 101, ok_sp, sp, sizeof a_sp.b, g_micro_speech_quantized_model_data_size);
      reply(0, r, 134);
    } else if (cmd == 'H') {   // hello_world: sel (0 float, 1 int8), count (2), then count x 4-byte inputs; returns count x (4-byte output, 4-byte cycles)
      if (n < 3) { reply(3, 0, 0); continue; }
      uint8_t sel = payload[0]; uint16_t cnt = payload[1] | payload[2] << 8;
      tflite::MicroInterpreter* it = sel ? hi : hf;
      if (n != 3 + 4u * cnt || !(sel ? ok_hi : ok_hf)) { reply(3, 0, 0); continue; }
      uint16_t k; reply_begin(0, 8 * cnt, &k);
      for (uint16_t i = 0; i < cnt; i++) {
        const uint8_t* in = payload + 3 + 4 * i; uint8_t o[8]; uint32_t t0, dt;
        if (sel) it->input(0)->data.int8[0] = (int8_t)in[0]; else memcpy(it->input(0)->data.f, in, 4);
        t0 = io_cycles(); TfLiteStatus s = it->Invoke(); dt = io_cycles() - t0;
        if (s != kTfLiteOk) dt = 0xFFFFFFFFu;
        if (sel) put32(o, (uint32_t)(uint8_t)it->output(0)->data.int8[0]); else memcpy(o, it->output(0)->data.f, 4);
        put32(o + 4, dt); reply_bytes(o, 8, &k);
      }
      reply_end(k);
    } else if (cmd == 'P') {   // reset the audio preprocessor (its noise-reduction state starts again, as in a fresh interpreter)
      make_pre(); r[0] = ok_pre; reply(ok_pre ? 0 : 4, r, 1);
    } else if (cmd == 'F') {   // one 30 ms window: 480 16-bit samples in, 40 int8 features out
      if (!ok_pre || n != 2 * WINDOW_SAMPLES) { reply(3, 0, 0); continue; }
      memcpy(pre->input(0)->data.i16, payload, n);
      uint32_t t0 = io_cycles(); TfLiteStatus s = pre->Invoke(); uint32_t dt = io_cycles() - t0;
      if (s != kTfLiteOk) { reply(4, 0, 0); continue; }
      uint16_t k; reply_begin(0, 4 + FEATURE_SIZE, &k); put32(r, dt); reply_bytes(r, 4, &k);
      reply_bytes((const uint8_t*)pre->output(0)->data.int8, FEATURE_SIZE, &k); reply_end(k);
    } else if (cmd == 'M') {   // keyword model: 49 x 40 int8 features in, 4 int8 scores out (silence, unknown, yes, no)
      if (!ok_sp || n != FEATURE_SIZE * FEATURE_COUNT) { reply(3, 0, 0); continue; }
      memcpy(sp->input(0)->data.int8, payload, n);
      uint32_t t0 = io_cycles(); TfLiteStatus s = sp->Invoke(); uint32_t dt = io_cycles() - t0;
      if (s != kTfLiteOk) { reply(4, 0, 0); continue; }
      uint16_t k; reply_begin(0, 4 + sp->output(0)->bytes, &k); put32(r, dt); reply_bytes(r, 4, &k);
      reply_bytes((const uint8_t*)sp->output(0)->data.int8, sp->output(0)->bytes, &k); reply_end(k);
    } else reply(5, 0, 0);
#endif
  }
}
