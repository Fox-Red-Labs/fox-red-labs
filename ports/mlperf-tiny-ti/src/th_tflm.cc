// SPDX-License-Identifier: BSD-3-Clause
//
// The submitter side of the MLPerf Tiny device API (third-party/mlperf-tiny/api/submitter_implemented.h) for the four
// int8 reference models on TensorFlow Lite Micro. Board-neutral: all I/O goes through mlp_port.h.
//
//   -DMLP_MODEL=1 keyword spotting (kws01)   input 490 int8 bytes, 12 scores out
//   -DMLP_MODEL=2 anomaly detection (ad01)   input 640 float32 (2,560 bytes), one mean-squared-error out
//   -DMLP_MODEL=3 image classification (ic01) input 3,072 uint8 bytes, 10 scores out
//   -DMLP_MODEL=4 visual wake words (vww01)  input 27,648 uint8 bytes, 2 scores out
//   -DMLP_ARENA_BYTES=<n>  tensor arena
//   -DTH_MODEL_VERSION=EE_MODEL_VERSION_KWS01 (and so on) and -DMAX_DB_INPUT_SIZE=<input bytes> are set by the build.
//
// Input and result handling follow the benchmark's reference ports (mlcommons/tiny, benchmark/reference_submissions):
// the bytes the runner sends are turned into the int8 input tensor once per `infer` command, outside the timed loop.
// One difference, on purpose: th_infer() writes the prepared input into the tensor before every Invoke(), because TFLM may
// reuse the input tensor's memory for later layers, and a second Invoke() would then run on leftovers. The copy is inside
// the timed loop, so it can only make the reported time longer.
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "tensorflow/lite/micro/micro_interpreter.h"
#include "tensorflow/lite/micro/micro_mutable_op_resolver.h"

extern "C" {
#include "api/internally_implemented.h"
#include "api/submitter_implemented.h"
#include "mlp_port.h"

// No fused multiply-add anywhere in this file: the anomaly-detection error sum must give the same digits on a core
// with a fused instruction (the Mac, a Cortex-M33 with FPU) as on one without, and as tests/check_bitexact.py computes.
#pragma STDC FP_CONTRACT OFF
extern const unsigned char g_model[];
extern const unsigned int g_model_len;
extern uint8_t gp_buff[];   // the runner's input bytes (internally_implemented.cpp)
void DebugLog(const char*) {}
}

#ifndef MLP_MODEL
#error "set MLP_MODEL to 1 (kws), 2 (ad), 3 (ic) or 4 (vww)"
#endif
#ifndef MLP_ARENA_BYTES
#error "set MLP_ARENA_BYTES"
#endif
#if MLP_MODEL == 1
#define MLP_IN 490
#define MLP_OUT 12
#elif MLP_MODEL == 2
#define MLP_IN 640
#define MLP_OUT 640
#elif MLP_MODEL == 3
#define MLP_IN 3072
#define MLP_OUT 10
#elif MLP_MODEL == 4
#define MLP_IN 27648
#define MLP_OUT 2
#endif

#ifndef MLP_ARENA_SECTION
#define MLP_ARENA_SECTION
#endif
alignas(16) static uint8_t g_arena[MLP_ARENA_BYTES] MLP_ARENA_SECTION;
static tflite::MicroInterpreter* g_interp;
static TfLiteTensor* g_in;
static TfLiteTensor* g_out;
static int8_t g_prepared[MLP_IN];   // the int8 input tensor, built once per `infer` command
static uint8_t g_ready;

// ---- text out ----
extern "C" int th_vprintf(const char* fmt, va_list ap) {
  char b[160];
  int n = vsnprintf(b, sizeof b, fmt, ap);
  for (int i = 0; i < n && i < (int)sizeof b - 1; i++) mlp_port_putchar(b[i]);
  return n;
}
extern "C" void th_printf(const char* fmt, ...) {
  va_list ap; va_start(ap, fmt); th_vprintf(fmt, ap); va_end(ap);
}
// A value with three decimals, without the C library's float formatting (many small libraries lack it).
// round_it = 1 prints like "%.3f"; 0 cuts the digits off, as the keyword-spotting reference port does.
static void put_fixed3(float v, int round_it) {
  if (v < 0) { mlp_port_putchar('-'); v = -v; }
  double s = (double)v * 1000.0;
  unsigned long k = (unsigned long)(round_it ? s + 0.5 : s);
  th_printf("%lu.%lu%lu%lu", k / 1000u, (k / 100u) % 10u, (k / 10u) % 10u, k % 10u);
}

// ---- required API ----
extern "C" char th_getchar(void) { return (char)mlp_port_getchar(); }
extern "C" void th_serialport_initialize(void) { mlp_port_init(); }
extern "C" void th_timestamp(void) { th_printf(EE_MSG_TIMESTAMP, mlp_port_micros()); }
extern "C" void th_timestamp_initialize(void) {
  th_printf(EE_MSG_TIMESTAMP_MODE);
  th_timestamp();
}

extern "C" void th_final_initialize(void) {
  static tflite::MicroMutableOpResolver<7> res;
  res.AddAdd(); res.AddAveragePool2D(); res.AddConv2D(); res.AddDepthwiseConv2D();
  res.AddFullyConnected(); res.AddReshape(); res.AddSoftmax();
  static tflite::MicroInterpreter interp(tflite::GetModel(g_model), res, g_arena, MLP_ARENA_BYTES);
  g_interp = &interp;
  if (interp.AllocateTensors() != kTfLiteOk) { th_printf("e-[AllocateTensors failed, arena %d]\r\n", (int)MLP_ARENA_BYTES); return; }
  g_in = interp.input(0);
  g_out = interp.output(0);
  if ((int)g_in->bytes != MLP_IN || (int)g_out->bytes != MLP_OUT) {
    th_printf("e-[model has %d in and %d out bytes, build expects %d and %d]\r\n", (int)g_in->bytes, (int)g_out->bytes, MLP_IN, MLP_OUT);
    return;
  }
  g_ready = 1;
  th_printf("m-arena-used-[%d]-of-[%d]\r\n", (int)interp.arena_used_bytes(), (int)MLP_ARENA_BYTES);
}

extern "C" void th_load_tensor(void) {
  if (!g_ready) return;
#if MLP_MODEL == 1
  memcpy(g_prepared, gp_buff, MLP_IN);                       // already int8 at the model's input scale
#elif MLP_MODEL == 2
  const float scale = g_in->params.scale; const int zp = g_in->params.zero_point;
  for (int i = 0; i < MLP_IN; i++) {                         // float32 little-endian features, quantized here
    float x; memcpy(&x, gp_buff + 4 * i, 4);
    float q = x / scale; long r = (long)(q < 0 ? q - 0.5f : q + 0.5f) + zp;
    g_prepared[i] = (int8_t)(r < -128 ? -128 : r > 127 ? 127 : r);
  }
#else
  for (int i = 0; i < MLP_IN; i++) g_prepared[i] = (int8_t)((int)gp_buff[i] - 128);   // uint8 pixels to int8
#endif
}

extern "C" void th_infer(void) {
  if (!g_ready) return;
  memcpy(g_in->data.int8, g_prepared, MLP_IN);
  g_interp->Invoke();
}

extern "C" void th_results(void) {
  if (!g_ready) { th_printf("m-results-[0]\r\n"); return; }
  const float scale = g_out->params.scale; const int zp = g_out->params.zero_point;
  th_printf("m-results-[");
#if MLP_MODEL == 2
  float sum = 0;                                             // mean squared error between input features and the model's output
  for (int i = 0; i < MLP_OUT; i++) {
    float x; memcpy(&x, gp_buff + 4 * i, 4);
    float d = (float)((int)g_out->data.int8[i] - zp) * scale - x;
    sum += d * d;
  }
  put_fixed3(sum / MLP_OUT, 1);
#else
  for (int i = 0; i < MLP_OUT; i++) {
    if (i) mlp_port_putchar(',');
    put_fixed3((float)((int)g_out->data.int8[i] - zp) * scale, MLP_MODEL == 1 ? 0 : 1);
  }
#endif
  th_printf("]\r\n");
}

// ---- optional API and the C library hooks ----
extern "C" void th_pre(void) {}
extern "C" void th_post(void) {}
extern "C" void th_command_ready(char volatile* msg) { ee_serial_command_parser_callback((char*)msg); }
extern "C" int th_strncmp(const char* a, const char* b, size_t n) { return strncmp(a, b, n); }
extern "C" char* th_strncpy(char* d, const char* s, size_t n) { return strncpy(d, s, n); }
extern "C" size_t th_strnlen(const char* s, size_t n) { size_t i = 0; while (i < n && s[i]) i++; return i; }
extern "C" char* th_strcat(char* d, const char* s) { return strcat(d, s); }
extern "C" char* th_strtok(char* s, const char* sep) { return strtok(s, sep); }
extern "C" int th_atoi(const char* s) { return atoi(s); }
extern "C" void* th_memset(void* b, int c, size_t n) { return memset(b, c, n); }
extern "C" void* th_memcpy(void* d, const void* s, size_t n) { return memcpy(d, s, n); }

extern "C" void mlp_main(void) {
  ee_benchmark_initialize();
  for (;;) ee_serial_callback(th_getchar());
}
