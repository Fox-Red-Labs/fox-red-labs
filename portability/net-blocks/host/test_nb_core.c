/* SPDX-License-Identifier: BSD-3-Clause. Host tests for nb_core: cc -I.. test_nb_core.c ../nb_core.c && ./a.out */
#include <stdio.h>
#include <string.h>
#include "nb_core.h"
static int fails, runs;
#define CHECK(c) do { runs++; if (!(c)) { fails++; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
static void reply(uint8_t *r, uint32_t os, uint32_t of, uint32_t s, uint32_t f)
{
    memset(r, 0, 48); r[0] = (0 << 6) | (4 << 3) | 4; r[1] = 2;
    for (int i = 0; i < 4; i++) { r[24+i] = os >> (24-8*i); r[28+i] = of >> (24-8*i); r[40+i] = s >> (24-8*i); r[44+i] = f >> (24-8*i); }
}
int main(void)
{
    uint8_t q[48], r[48]; int64_t ms; uint8_t st;
    nb_sntp_build(q, 7, 9); CHECK(q[0] == 0x23 && q[43] == 7 && q[47] == 9);
    /* normal: 2026-11-13 12:00:00 UTC = unix 1794571200 */
    uint32_t ntp = 1794571200u + NB_NTP_UNIX_OFFSET;
    reply(r, 7, 9, ntp, 0x80000000u); CHECK(nb_sntp_parse(r, 48, 7, 9, &ms, &st) == NB_OK && ms == 1794571200500LL && st == 2);
    /* boundaries: 47 bytes, 0 bytes, 1 byte over (extension fields are fine) */
    CHECK(nb_sntp_parse(r, 47, 7, 9, &ms, &st) == NB_SHORT); CHECK(nb_sntp_parse(r, 0, 7, 9, &ms, &st) == NB_SHORT);
    CHECK(nb_sntp_parse(r, 48, 7, 9, &ms, NULL) == NB_OK);
    /* era: 2036-02-07 06:28:16 UTC is NTP 2^32 -> seconds 0..; 2040-01-01 = unix 2208988800 */
    reply(r, 7, 9, (uint32_t)(2208988800ULL + NB_NTP_UNIX_OFFSET - 4294967296ULL), 0); CHECK(nb_sntp_parse(r, 48, 7, 9, &ms, &st) == NB_OK && ms == 2208988800000LL);
    reply(r, 7, 9, 0x80000000u, 0); CHECK(nb_sntp_parse(r, 48, 7, 9, &ms, &st) == NB_OK && ms == (0x80000000LL - 2208988800LL) * 1000);
    reply(r, 7, 9, 0xFFFFFFFFu, 0xFFFFFFFFu); CHECK(nb_sntp_parse(r, 48, 7, 9, &ms, &st) == NB_OK && ms % 1000 == 999);
    /* faults */
    reply(r, 7, 9, ntp, 0); r[1] = 0; CHECK(nb_sntp_parse(r, 48, 7, 9, &ms, &st) == NB_KISS);
    reply(r, 7, 9, ntp, 0); r[0] = (3 << 6) | (4 << 3) | 4; CHECK(nb_sntp_parse(r, 48, 7, 9, &ms, &st) == NB_ALARM);
    reply(r, 7, 9, ntp, 0); r[0] = (4 << 3) | 3; CHECK(nb_sntp_parse(r, 48, 7, 9, &ms, &st) == NB_BAD_MODE);
    reply(r, 7, 9, ntp, 0); r[0] = (0 << 3) | 4; CHECK(nb_sntp_parse(r, 48, 7, 9, &ms, &st) == NB_BAD_VERSION);
    reply(r, 7, 9, ntp, 0); r[0] = (5 << 3) | 4; CHECK(nb_sntp_parse(r, 48, 7, 9, &ms, &st) == NB_BAD_VERSION);
    reply(r, 7, 9, 0, 0); CHECK(nb_sntp_parse(r, 48, 7, 9, &ms, &st) == NB_ZERO_TIME);
    reply(r, 8, 9, ntp, 0); CHECK(nb_sntp_parse(r, 48, 7, 9, &ms, &st) == NB_ORIGIN_MISMATCH);
    /* HTTP head */
    int s; long cl; size_t hl;
    const char *ok = "HTTP/1.1 200 OK\r\nContent-Length: 12\r\nX: y\r\n\r\nhello world!";
    CHECK(nb_http_head(ok, strlen(ok), &s, &cl, &hl) == 0 && s == 200 && cl == 12 && hl == strlen(ok) - 12);
    const char *nolen = "HTTP/1.0 404 Not Found\r\n\r\n"; CHECK(nb_http_head(nolen, strlen(nolen), &s, &cl, &hl) == 0 && s == 404 && cl == -1);
    const char *zero = "HTTP/1.1 204 No Content\r\ncontent-length: 0\r\n\r\n"; CHECK(nb_http_head(zero, strlen(zero), &s, &cl, &hl) == 0 && cl == 0);
    const char *part = "HTTP/1.1 200 OK\r\nContent-Len"; CHECK(nb_http_head(part, strlen(part), &s, &cl, &hl) == 1);
    CHECK(nb_http_head("", 0, &s, &cl, &hl) == 1);
    const char *bad = "FTP/1.1 200 OK\r\n\r\n"; CHECK(nb_http_head(bad, strlen(bad), &s, &cl, &hl) == -1);
    const char *bad2 = "HTTP/1.1 2x0 OK\r\n\r\n"; CHECK(nb_http_head(bad2, strlen(bad2), &s, &cl, &hl) == -1);
    const char *badcl = "HTTP/1.1 200 OK\r\nContent-Length: 12x\r\n\r\n"; CHECK(nb_http_head(badcl, strlen(badcl), &s, &cl, &hl) == -1);
    const char *ch = "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n"; CHECK(nb_http_head(ch, strlen(ch), &s, &cl, &hl) == -2);
    static char big[5000]; memset(big, 'a', sizeof big); CHECK(nb_http_head(big, sizeof big, &s, &cl, &hl) == -1);   /* endless head */
    /* URL */
    int tls, port; char h[32], p[32];
    CHECK(nb_url_split("http://a.b:8080/x?y=1", &tls, h, sizeof h, &port, p, sizeof p) == 0 && !tls && port == 8080 && !strcmp(h, "a.b") && !strcmp(p, "/x?y=1"));
    CHECK(nb_url_split("https://host", &tls, h, sizeof h, &port, p, sizeof p) == 0 && tls && port == 443 && !strcmp(p, "/"));
    CHECK(nb_url_split("http://h:65535/", &tls, h, sizeof h, &port, p, sizeof p) == 0 && port == 65535);
    CHECK(nb_url_split("http://h:65536/", &tls, h, sizeof h, &port, p, sizeof p) == -1);
    CHECK(nb_url_split("http://h:0/", &tls, h, sizeof h, &port, p, sizeof p) == -1);
    CHECK(nb_url_split("http://h:/", &tls, h, sizeof h, &port, p, sizeof p) == -1);
    CHECK(nb_url_split("http:///x", &tls, h, sizeof h, &port, p, sizeof p) == -1);
    CHECK(nb_url_split("ftp://h/", &tls, h, sizeof h, &port, p, sizeof p) == -1);
    CHECK(nb_url_split("http://aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa/", &tls, h, sizeof h, &port, p, sizeof p) == -1);
    /* deadline: not expired at the limit, expired one ms after, still right when the counter wraps */
    CHECK(!nb_deadline_expired(1000, 1000, 3000)); CHECK(!nb_deadline_expired(1000, 4000, 3000)); CHECK(nb_deadline_expired(1000, 4001, 3000));
    CHECK(!nb_deadline_expired(0xFFFFFF00u, 100, 3000)); CHECK(nb_deadline_expired(0xFFFFFF00u, 3000, 3000));
    printf("%d checks, %d failed\n", runs, fails);
    return fails != 0;
}
