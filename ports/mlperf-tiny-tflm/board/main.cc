// MLPerf Tiny reference models through TensorFlow Lite Micro on the LP-AM13E230 (Cortex-M33, 200 MHz).
// One model per image (MODEL_ID 1 kws, 2 ad, 3 ic, 4 vww). The host sends an int8 input tensor over the UART,
// the board runs one inference and returns the int8 output tensor and the cycles Invoke() took (DWT counter).
// Unofficial: not a submission; the board's neural accelerator is not used.
#include <stdint.h>
#include <string.h>
extern "C" {
#include "device.h"
#include "ti_sdk_dl_config.h"
}
#include "tensorflow/lite/micro/micro_interpreter.h"
#include "tensorflow/lite/micro/micro_mutable_op_resolver.h"

#ifndef MODEL_ID
#error MODEL_ID
#endif
#ifndef ARENA_BYTES
#define ARENA_BYTES 8192
#endif
extern "C" const unsigned char g_model[];
extern "C" const unsigned int g_model_len;
extern "C" void DebugLog(const char*) {}
extern "C" void __cxa_pure_virtual() { for (;;) {} }

#define UART UART_0_INST
alignas(16) static uint8_t arena[ARENA_BYTES] __attribute__((section(".tflm_arena")));
static uint8_t scratch[16];

static inline void txb(uint8_t c) { while (DL_UART_isTXFIFOFull(UART)) {} DL_UART_transmitData(UART, c); }
static inline uint8_t rxb(void) { while (DL_UART_isRXFIFOEmpty(UART)) {} return (uint8_t)DL_UART_receiveData(UART); }

// reply: 5A status len(2) payload ck(2); the payload is p (n bytes) followed by q (m bytes)
static void reply2(uint8_t status, const uint8_t* p, uint16_t n, const uint8_t* q, uint16_t m) {
  uint16_t ck = status + ((n + m) & 0xff) + ((n + m) >> 8);
  txb(0x5A); txb(status); txb((n + m) & 0xff); txb((n + m) >> 8);
  for (uint16_t i = 0; i < n; i++) { txb(p[i]); ck += p[i]; }
  for (uint16_t i = 0; i < m; i++) { txb(q[i]); ck += q[i]; }
  txb(ck & 0xff); txb(ck >> 8);
  while (DL_UART_isBusy(UART)) {}
}
static void reply(uint8_t status, const uint8_t* p, uint16_t n) { reply2(status, p, n, 0, 0); }
static void put32(uint8_t* p, uint32_t v) { p[0] = v; p[1] = v >> 8; p[2] = v >> 16; p[3] = v >> 24; }

#ifdef SRAM3_SBUS
static uint8_t sram3_ok;
#endif
int main(void) {
  Device_Init();
  SYSCFG_DL_init();
#ifdef SRAM3_SBUS
  // After clock set-up: the SDK runs DL_FRI_setReadWaitStates from SRAM3 on the code bus (.TI.ramfunc, 64 B), so the switch must come after it.
  // The 32 kB SRAM3 block is on the code bus (0x00C18000) by default. Move it to the data bus, where it follows the 96 kB block
  // (0x20018000 to 0x20020000), so one arena can use 112 kB. Nothing but the arena lives there.
  DL_SYSCTL_setSRAM3BusMux(DL_SYSCTL_SRAM_SBUS);
  {
    volatile uint32_t* p = (volatile uint32_t*)0x20018000u; uint32_t bad = 0;
    for (uint32_t i = 0; i < 0x2000; i++) p[i] = 0xA5A50000u ^ i;
    for (uint32_t i = 0; i < 0x2000; i++) if (p[i] != (0xA5A50000u ^ i)) bad++;
    for (uint32_t i = 0; i < 0x2000; i++) p[i] = ~(0xA5A50000u ^ i);
    for (uint32_t i = 0; i < 0x2000; i++) if (p[i] != ~(0xA5A50000u ^ i)) bad++;
    sram3_ok = (bad == 0);
  }
#endif
  CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
  DWT->CYCCNT = 0;
  DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;

  static tflite::MicroMutableOpResolver<7> res;
  res.AddAdd(); res.AddAveragePool2D(); res.AddConv2D(); res.AddDepthwiseConv2D();
  res.AddFullyConnected(); res.AddReshape(); res.AddSoftmax();
  const tflite::Model* model = tflite::GetModel(g_model);
  static tflite::MicroInterpreter interp(model, res, arena, ARENA_BYTES);
  uint8_t ready = (interp.AllocateTensors() == kTfLiteOk);
  TfLiteTensor* in = interp.input(0);
  TfLiteTensor* out = interp.output(0);

  for (;;) {
    // frame: A5 cmd len_lo len_hi payload ck_lo ck_hi   (ck = 16-bit sum of cmd, len bytes and payload)
    while (rxb() != 0xA5) {}
    uint8_t cmd = rxb(); uint16_t n = rxb(); n |= (uint16_t)rxb() << 8;
    uint16_t ck = cmd + (n & 0xff) + (n >> 8);
    // an inference input is received straight into the input tensor (no second copy in RAM)
    bool direct = (cmd == 'R' && ready && n == in->bytes);
    for (uint16_t i = 0; i < n; i++) {
      uint8_t b = rxb(); ck += b;
      if (direct) in->data.int8[i] = (int8_t)b; else scratch[i & 15] = b;
    }
    uint16_t rk = rxb(); rk |= (uint16_t)rxb() << 8;
    if (rk != ck) { reply(1, 0, 0); continue; }
    uint8_t r[48];
    if (cmd == 'I') {           // info: model id, ready flag, in/out bytes, arena used and size, scales, build flavour
      memset(r, 0, sizeof r);
      r[0] = MODEL_ID; r[1] = ready;
      if (ready) {
        r[2] = in->bytes; r[3] = in->bytes >> 8; r[4] = out->bytes; r[5] = out->bytes >> 8;
        put32(r + 6, interp.arena_used_bytes()); put32(r + 10, ARENA_BYTES);
        memcpy(r + 14, &in->params.scale, 4); put32(r + 18, in->params.zero_point);
        memcpy(r + 22, &out->params.scale, 4); put32(r + 26, out->params.zero_point);
      }
#ifdef CMSIS_NN
      r[30] = 1;
#endif
#ifdef SRAM3_SBUS
      r[30] |= (sram3_ok ? 2 : 0);
#endif
      put32(r + 31, g_model_len);
      reply(0, r, 35);
    } else if (cmd == 'C') {    // cycle counter, to check the clock against the host's
      put32(r, DWT->CYCCNT); reply(0, r, 4);
    } else if (cmd == 'R') {    // one inference
      if (!direct) { reply(3, 0, 0); continue; }
      uint32_t t0 = DWT->CYCCNT;
      TfLiteStatus s = interp.Invoke();
      uint32_t dt = DWT->CYCCNT - t0;
      if (s != kTfLiteOk) { reply(4, 0, 0); continue; }
      put32(r, dt);
      reply2(0, r, 4, (const uint8_t*)out->data.int8, out->bytes);
    } else reply(5, 0, 0);
  }
}
