// Runs a model with TFLM reference kernels on the Mac: reads raw int8 inputs from a file (N x in_bytes), writes the outputs.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "tensorflow/lite/micro/micro_interpreter.h"
#include "tensorflow/lite/micro/micro_mutable_op_resolver.h"
extern "C" void DebugLog(const char* s) { fputs(s, stderr); }
int main(int argc, char** argv) {
  FILE* f = fopen(argv[1], "rb"); fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
  unsigned char* m = (unsigned char*)aligned_alloc(16, (n + 15) & ~15L); fread(m, 1, n, f); fclose(f);
  static uint8_t arena[1 << 20];
  tflite::MicroMutableOpResolver<7> res; res.AddAdd(); res.AddAveragePool2D(); res.AddConv2D(); res.AddDepthwiseConv2D(); res.AddFullyConnected(); res.AddReshape(); res.AddSoftmax();
  tflite::MicroInterpreter it(tflite::GetModel(m), res, arena, sizeof arena);
  if (it.AllocateTensors() != kTfLiteOk) { fprintf(stderr, "alloc failed\n"); return 1; }
  size_t ib = it.input(0)->bytes, ob = it.output(0)->bytes;
  FILE* in = fopen(argv[2], "rb"); FILE* out = fopen(argv[3], "wb");
  signed char* buf = (signed char*)malloc(ib);
  while (fread(buf, 1, ib, in) == ib) { memcpy(it.input(0)->data.int8, buf, ib); if (it.Invoke() != kTfLiteOk) return 2; fwrite(it.output(0)->data.int8, 1, ob, out); }
  fprintf(stderr, "arena_used=%zu\n", it.arena_used_bytes());
}
