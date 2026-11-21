/* SPDX-License-Identifier: BSD-3-Clause */
#include "nb_core.h"
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

static void put32(uint8_t *p, uint32_t v) { p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = v; }
static uint32_t get32(const uint8_t *p) { return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3]; }

void nb_sntp_build(uint8_t pkt[NB_SNTP_LEN], uint32_t tx_sec, uint32_t tx_frac)
{
    memset(pkt, 0, NB_SNTP_LEN);
    pkt[0] = (0u << 6) | (4u << 3) | 3u;        /* LI 0, version 4, mode 3 (client) */
    put32(pkt + 40, tx_sec);
    put32(pkt + 44, tx_frac);
}

nb_err_t nb_sntp_parse(const uint8_t *p, size_t n, uint32_t tx_sec, uint32_t tx_frac, int64_t *unix_ms, uint8_t *stratum)
{
    if (n < NB_SNTP_LEN) return NB_SHORT;
    unsigned li = p[0] >> 6, vn = (p[0] >> 3) & 7u, mode = p[0] & 7u;
    if (vn < 1 || vn > 4) return NB_BAD_VERSION;
    if (mode != 4 && mode != 5) return NB_BAD_MODE;
    if (p[1] == 0) return NB_KISS;
    if (li == 3) return NB_ALARM;
    if (get32(p + 24) != tx_sec || get32(p + 28) != tx_frac) return NB_ORIGIN_MISMATCH;
    uint32_t s = get32(p + 40), f = get32(p + 44);
    if (s == 0 && f == 0) return NB_ZERO_TIME;
    int64_t unix_s = (s & 0x80000000u) ? (int64_t)s - NB_NTP_UNIX_OFFSET : (int64_t)s + 4294967296LL - NB_NTP_UNIX_OFFSET;
    *unix_ms = unix_s * 1000 + (int64_t)(((uint64_t)f * 1000u) >> 32);
    if (stratum) *stratum = p[1];
    return NB_OK;
}

static int ieq(const char *a, const char *b, size_t n) { for (size_t i = 0; i < n; i++) if (tolower((unsigned char)a[i]) != tolower((unsigned char)b[i])) return 0; return 1; }

int nb_http_head(const char *buf, size_t n, int *status, long *content_len, size_t *head_len)
{
    size_t end = 0;
    for (size_t i = 0; i + 3 < n; i++) if (buf[i] == '\r' && buf[i+1] == '\n' && buf[i+2] == '\r' && buf[i+3] == '\n') { end = i + 4; break; }
    if (!end) return (n > 4096) ? -1 : 1;
    if (end < 12 || !ieq(buf, "HTTP/1.", 7) || (buf[7] != '0' && buf[7] != '1') || buf[8] != ' ') return -1;
    if (!isdigit((unsigned char)buf[9]) || !isdigit((unsigned char)buf[10]) || !isdigit((unsigned char)buf[11])) return -1;
    *status = (buf[9] - '0') * 100 + (buf[10] - '0') * 10 + (buf[11] - '0');
    *content_len = -1; *head_len = end;
    for (size_t i = 0; i < end;) {
        size_t j = i; while (j + 1 < end && !(buf[j] == '\r' && buf[j+1] == '\n')) j++;
        size_t len = j - i;
        if (len > 15 && ieq(buf + i, "content-length:", 15)) {
            char tmp[16]; size_t k = i + 15; while (k < j && buf[k] == ' ') k++;
            size_t m = 0; while (k < j && m < sizeof tmp - 1 && isdigit((unsigned char)buf[k])) tmp[m++] = buf[k++];
            if (!m || k != j) return -1;
            tmp[m] = 0; *content_len = atol(tmp);
        } else if (len > 18 && ieq(buf + i, "transfer-encoding:", 18)) {
            for (size_t k = i + 18; k + 7 <= j; k++) if (ieq(buf + k, "chunked", 7)) return -2;
        }
        i = j + 2;
    }
    return 0;
}

int nb_url_split(const char *url, int *tls, char *host, size_t host_cap, int *port, char *path, size_t path_cap)
{
    const char *p;
    if (!strncmp(url, "http://", 7)) { *tls = 0; *port = 80; p = url + 7; }
    else if (!strncmp(url, "https://", 8)) { *tls = 1; *port = 443; p = url + 8; }
    else return -1;
    size_t i = 0;
    while (p[i] && p[i] != ':' && p[i] != '/') i++;
    if (i == 0 || i >= host_cap) return -1;
    memcpy(host, p, i); host[i] = 0; p += i;
    if (*p == ':') {
        p++; long v = 0; int digits = 0;
        while (isdigit((unsigned char)*p)) { v = v * 10 + (*p++ - '0'); if (++digits > 5) return -1; }
        if (!digits || v < 1 || v > 65535) return -1;
        *port = (int)v;
    }
    if (*p == 0) p = "/"; else if (*p != '/') return -1;
    if (strlen(p) >= path_cap) return -1;
    strcpy(path, p);
    return 0;
}

int nb_deadline_expired(uint32_t start_ms, uint32_t now_ms, uint32_t limit_ms) { return (uint32_t)(now_ms - start_ms) > limit_ms; }
