/* Shared by the secure and the non-secure image: the entry functions the secure image exports through the NSC region. */
#ifndef TZ_API_H
#define TZ_API_H
#include <stdint.h>

#define TZ_OK 0
#define TZ_ERR_ADDR (-1) /* a pointer is not non-secure memory the caller may use */
#define TZ_ERR_LEN (-2)  /* length over TZ_MAX_MSG */
#define TZ_MAX_MSG 1024u

typedef struct {
    uint32_t count;  /* SecureFaults taken from non-secure code and recovered */
    uint32_t sfsr;   /* SAU SFSR at the last one */
    uint32_t sfar;   /* SAU SFAR at the last one */
    uint32_t pc;     /* stacked non-secure PC of the faulting instruction */
} tz_fault_t;

typedef struct {
    uint32_t msplim_s, psplim_s;   /* read back in the secure world */
    uint32_t stack_base_s;         /* the value they must hold */
    uint32_t msplim_ns, psplim_ns; /* read back by the secure world with MRS _NS */
    uint32_t stack_base_ns;        /* the value they must hold */
} tz_status_t;

typedef struct {
    uint32_t flash_key; /* test help only: where the key sits in secure flash */
    uint32_t sram_key;  /* ... and its copy in secure SRAM */
    uint32_t flash_key_ns_alias; /* the same flash bytes through the non-secure alias (0x0000_0000 window) */
    uint32_t sram_secure_end;    /* first byte after secure SRAM */
} tz_addrs_t;

#if defined(TZ_NS_SIDE)
int32_t tz_hmac(const uint8_t *msg, uint32_t len, uint8_t *out32);
uint32_t tz_counter_next(void);
int32_t tz_fault_get(tz_fault_t *out);
int32_t tz_status(tz_status_t *out);
int32_t tz_test_addrs(tz_addrs_t *out);
/* Test help: HMAC of the ramp message of len bytes by hardware and by software; cycles of each; returns TZ_OK when the two tags are equal */
int32_t tz_hmac_bench(uint32_t len, uint32_t *cyc_hw, uint32_t *cyc_sw);
#endif
#endif
