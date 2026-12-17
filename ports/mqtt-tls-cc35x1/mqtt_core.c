/* SPDX-License-Identifier: BSD-3-Clause */
#include <string.h>
#include "mqtt_core.h"

static size_t put_str(uint8_t *p, const char *s, size_t n) { p[0] = (uint8_t)(n >> 8); p[1] = (uint8_t)n; memcpy(p + 2, s, n); return n + 2; }

size_t mq_connect(uint8_t *b, size_t cap, const char *cid, uint16_t ka)
{
    size_t n = strlen(cid), body = 10 + 2 + n;
    if (body >= 128 || cap < body + 2) return 0;
    b[0] = 0x10; b[1] = (uint8_t)body;
    static const uint8_t vh[] = { 0, 4, 'M', 'Q', 'T', 'T', 4, 0x02 };   /* protocol 4, clean session */
    memcpy(b + 2, vh, sizeof vh); b[10] = (uint8_t)(ka >> 8); b[11] = (uint8_t)ka;
    put_str(b + 12, cid, n);
    return body + 2;
}
size_t mq_publish(uint8_t *b, size_t cap, const char *topic, const uint8_t *pl, size_t len)
{
    size_t tn = strlen(topic), body = 2 + tn + len;
    if (body >= 128 || cap < body + 2) return 0;
    b[0] = 0x30; b[1] = (uint8_t)body;
    put_str(b + 2, topic, tn); memcpy(b + 4 + tn, pl, len);
    return body + 2;
}
size_t mq_subscribe(uint8_t *b, size_t cap, uint16_t id, const char *topic)
{
    size_t tn = strlen(topic), body = 2 + 2 + tn + 1;
    if (body >= 128 || cap < body + 2) return 0;
    b[0] = 0x82; b[1] = (uint8_t)body; b[2] = (uint8_t)(id >> 8); b[3] = (uint8_t)id;
    put_str(b + 4, topic, tn); b[4 + 2 + tn] = 0;
    return body + 2;
}
size_t mq_pingreq(uint8_t *b, size_t cap) { if (cap < 2) return 0; b[0] = 0xC0; b[1] = 0; return 2; }
size_t mq_disconnect(uint8_t *b, size_t cap) { if (cap < 2) return 0; b[0] = 0xE0; b[1] = 0; return 2; }

int mq_parse(const uint8_t *b, size_t n, mq_pkt_t *o)
{
    if (n < 2) return 0;
    size_t len = 0, mul = 1, i = 1;
    for (;; i++) {
        if (i >= n) return 0;
        len += (size_t)(b[i] & 0x7F) * mul;
        if (!(b[i] & 0x80)) { i++; break; }
        mul *= 128; if (mul > 128u * 128u * 128u) return -1;
    }
    if (n < i + len) return 0;
    memset(o, 0, sizeof *o);
    o->type = b[0] >> 4;
    const uint8_t *p = b + i;
    if (o->type == MQ_CONNACK) { if (len != 2) return -1; o->rc = p[1]; }
    else if (o->type == MQ_SUBACK) { if (len < 3) return -1; o->rc = p[2]; }
    else if (o->type == MQ_PUBLISH) {
        if (((b[0] >> 1) & 3) != 0) return -1;                 /* QoS 0 only */
        if (len < 2) return -1;
        size_t tl = ((size_t)p[0] << 8) | p[1];
        if (2 + tl > len) return -1;
        o->topic = p + 2; o->topic_len = tl; o->payload = p + 2 + tl; o->payload_len = len - 2 - tl;
    }
    return (int)(i + len);
}
uint32_t mq_backoff_s(unsigned a) { return a >= 4 ? 60u : 5u << a; }
