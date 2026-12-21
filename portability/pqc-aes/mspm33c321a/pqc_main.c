/*
 * Post-quantum known-answer tests and timing on the LP-MSPM33C321A (Cortex-M33, 160 MHz, TI Arm Clang, NoRTOS, code in flash).
 * Board glue for the portable core in portability/pqc-join/core (the same code the CC1354P10 runs): runs the NIST ACVP known-answer
 * tests, then times ML-KEM-768 (mlkem-native) keygen, encaps and decaps and ML-DSA-44 (mldsa-native) keygen, sign and verify, painting
 * the stack before every call. The report goes to the RAM array pqc_log (the Education BoosterPack covers the backchannel UART pins);
 * pqc_flag is 0x50514301 when done. Read with: read_ram.py <bench.out> 120 --until pqc_flag=0x50514301 --text pqc_log
 * The join (UART exchange with a Mac) is not run here: nothing is wired for it.
 */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "ti_msp_dl_config.h"
#include "m33_timer.h"
#include "pqc_join.h"
#include "pqc_sign.h"
#include "pqc_sym.h"

#ifndef PQC_BUILD_ID
#define PQC_BUILD_ID "unknown"
#endif
#ifndef PQC_OPT
#define PQC_OPT "unknown"
#endif

char pqc_log[10240];
volatile uint32_t pqc_flag;
static unsigned llen;

static void log_add(const char *s)
{
	unsigned n = (unsigned)strlen(s);
	if (llen + n + 2U > sizeof pqc_log) return;
	memcpy(pqc_log + llen, s, n); llen += n; pqc_log[llen++] = '\n'; pqc_log[llen] = 0;
}

static uint64_t now(void) { return bench_cycles(); }
/* the human-readable lines the core prints are dropped: every number also arrives through result() */
static void out(const char *s) { (void)s; }
static void rand_bytes(uint8_t *o, size_t n) { for (size_t i = 0; i < n; i++) o[i] = (uint8_t)(i * 37u + 11u); } /* not used: no join here */
static int getline_(char *b, size_t m, uint32_t ms) { (void)b; (void)m; (void)ms; return -1; }

extern uint32_t __STACK_END;   /* top of .stack (TI linker) */
extern uint32_t __STACK_SIZE;  /* size of .stack, an absolute symbol */
#define STK_LOW ((uint32_t *)((uintptr_t)&__STACK_END - (uintptr_t)&__STACK_SIZE))
static void stack_paint(void)
{
	uint32_t *p = STK_LOW, sp;
	__asm volatile("mov %0, sp" : "=r"(sp));
	while ((uint32_t)p < sp - 64U) *p++ = 0xA5A5A5A5u;
}
static uint32_t stack_used(void)
{
	uint32_t *p = STK_LOW;
	while (p < &__STACK_END && *p == 0xA5A5A5A5u) p++;
	return (uint32_t)((uintptr_t)&__STACK_END - (uintptr_t)p);
}

static void result(const char *test, uint64_t cycles, int ok, const char *note)
{
	char b[200];
	snprintf(b, sizeof b, "R,pqc,%s,%lu,%s,%s", test, (unsigned long)cycles, ok ? "ok" : "FAIL", note);
	log_add(b);
}

static void info(const char *k, const char *v)
{
	char b[160];
	snprintf(b, sizeof b, "I,%s,%s", k, v);
	log_add(b);
}

static void sha_timing(void)
{
	static uint8_t m[1024]; uint8_t d[32]; uint32_t t[3]; int ok = 1;
	static const uint8_t e[32] = {0x78,0x5b,0x07,0x51,0xfc,0x2c,0x53,0xdc,0x14,0xa4,0xce,0x3d,0x80,0x0e,0x69,0xef,0x9c,0xe1,0x00,0x9e,0xb3,0x27,0xcc,0xf4,0x58,0xaf,0xe0,0x9c,0x24,0x2c,0x26,0xc9};
	char note[80];
	for (int i = 0; i < 1024; i++) m[i] = (uint8_t)i;
	for (int r = 0; r < 3; r++) { uint32_t t0 = (uint32_t)now(); pqc_sha256(m, sizeof m, d); t[r] = (uint32_t)now() - t0; ok &= memcmp(d, e, 32) == 0; }
	snprintf(note, sizeof note, "1024 bytes, runs %lu/%lu/%lu", (unsigned long)t[0], (unsigned long)t[1], (unsigned long)t[2]);
	result("sha256_1k_pqc_sym", t[1], ok, note);
}

int main(void)
{
	char b[120];
	SYSCFG_DL_init();
	bench_timer_start();
	info("image", "pqc");
	info("build", PQC_BUILD_ID);
	info("board", "lp_mspm33c321a");
	info("optimization", PQC_OPT);
	snprintf(b, sizeof b, "TI Arm Clang %d.%d.%d", __ti_major__, __ti_minor__, __ti_patchlevel__); info("compiler", b);
	info("sdk", "mspm33_sdk_1_04_00_00 nortos");
	snprintf(b, sizeof b, "%lu,CPU_HZ of the build", (unsigned long)CPU_HZ); info("cpu_hz", b);
	snprintf(b, sizeof b, "%lu", (unsigned long)(uintptr_t)&__STACK_SIZE); info("stack_size_bytes", b);
	{
		pqc_hal_t h = {now, CPU_HZ, rand_bytes, out, getline_, stack_paint, stack_used, result};
		int kat = pqc_kat(&h), dkat;
		if (kat) pqc_timing(&h);
		dkat = pqc_sign_kat(&h);
		if (dkat) pqc_sign_timing(&h);
		sha_timing();
		info("results", kat ? (dkat ? "kat pass" : "mlkem kat pass, mldsa kat FAIL") : "kat FAIL");
	}
	pqc_flag = 0x50514301u;
	for (;;) { }
}
