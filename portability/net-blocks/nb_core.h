/* SPDX-License-Identifier: BSD-3-Clause
 * Network building blocks, the parts that need no network: SNTP packet build and parse, HTTP response head parse.
 * Pure C, no board headers, so the same file runs in the host tests and on the LP-EM-CC35X1. */
#ifndef NB_CORE_H
#define NB_CORE_H
#include <stddef.h>
#include <stdint.h>

#define NB_SNTP_LEN 48u
#define NB_NTP_UNIX_OFFSET 2208988800u   /* seconds from 1900-01-01 to 1970-01-01 */

typedef enum {
    NB_OK = 0, NB_SHORT = -1, NB_BAD_MODE = -2, NB_KISS = -3, NB_ALARM = -4, NB_ZERO_TIME = -5, NB_BAD_VERSION = -6,
    NB_ORIGIN_MISMATCH = -7
} nb_err_t;

/* Writes an SNTPv4 client request. tx_sec/tx_frac go in the transmit field and come back in the origin field. */
void nb_sntp_build(uint8_t pkt[NB_SNTP_LEN], uint32_t tx_sec, uint32_t tx_frac);
/* Checks a reply and returns the server's transmit time as Unix milliseconds. Rejects short packets, a mode other
 * than 4, version 0 or above 4, stratum 0 (kiss of death), leap indicator 3 (clock not synchronized), a zero transmit
 * time, and an origin field that does not echo tx_sec/tx_frac. Seconds below 2^31 are read as era 1 (2036 to 2106). */
nb_err_t nb_sntp_parse(const uint8_t *p, size_t n, uint32_t tx_sec, uint32_t tx_frac, int64_t *unix_ms, uint8_t *stratum);

/* HTTP/1.x response head. Returns NB_OK with status, content length (-1 when absent) and the head length in bytes;
 * 1 when the blank line has not arrived yet; -1 malformed; -2 chunked (not supported, caller must say so). */
int nb_http_head(const char *buf, size_t n, int *status, long *content_len, size_t *head_len);
/* Splits "http://host:port/path" or "https://...". Returns 0 or -1 (too long, no host, port out of 1..65535). */
int nb_url_split(const char *url, int *tls, char *host, size_t host_cap, int *port, char *path, size_t path_cap);
/* Total deadline for one connection: nonzero once limit_ms has passed since start_ms, however much data arrived.
 * Unsigned subtraction, so a millisecond counter that wraps at 2^32 still works. */
int nb_deadline_expired(uint32_t start_ms, uint32_t now_ms, uint32_t limit_ms);
#endif
