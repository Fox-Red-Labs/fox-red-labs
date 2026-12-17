/* SPDX-License-Identifier: BSD-3-Clause
 * Checks of mqtt_core.c against packet bytes written out by hand from the MQTT 3.1.1 spec.
 * cc -Wall -Wextra -I.. test_mqtt_core.c ../mqtt_core.c -o test_mqtt_core && ./test_mqtt_core */
#include <stdio.h>
#include <string.h>
#include "mqtt_core.h"
static int fails, total;
#define CHECK(c) do { total++; if (!(c)) { fails++; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
int main(void)
{
    uint8_t b[160]; mq_pkt_t p;
    static const uint8_t conn[] = { 0x10,0x0F, 0,4,'M','Q','T','T',4,2, 0,60, 0,3,'c','c','1' };
    size_t n = mq_connect(b, sizeof b, "cc1", 60); CHECK(n == sizeof conn && !memcmp(b, conn, n));
    static const uint8_t pub[] = { 0x30,0x08, 0,3,'a','/','b', 'h','i','!' };
    n = mq_publish(b, sizeof b, "a/b", (const uint8_t *)"hi!", 3); CHECK(n == sizeof pub && !memcmp(b, pub, n));
    int r = mq_parse(b, n, &p); CHECK(r == (int)n && p.type == MQ_PUBLISH && p.topic_len == 3 && !memcmp(p.topic, "a/b", 3) && p.payload_len == 3 && !memcmp(p.payload, "hi!", 3));
    static const uint8_t sub[] = { 0x82,0x08, 0,1, 0,3,'a','/','b', 0 };
    n = mq_subscribe(b, sizeof b, 1, "a/b"); CHECK(n == sizeof sub && !memcmp(b, sub, n));
    CHECK(mq_pingreq(b, sizeof b) == 2 && b[0] == 0xC0 && b[1] == 0);
    CHECK(mq_disconnect(b, sizeof b) == 2 && b[0] == 0xE0);
    static const uint8_t ack[] = { 0x20,2,0,0 }, nack[] = { 0x20,2,0,5 }, sack[] = { 0x90,3,0,1,0 }, pong[] = { 0xD0,0 };
    CHECK(mq_parse(ack, 4, &p) == 4 && p.type == MQ_CONNACK && p.rc == 0);
    CHECK(mq_parse(nack, 4, &p) == 4 && p.rc == 5);
    CHECK(mq_parse(sack, 5, &p) == 5 && p.type == MQ_SUBACK && p.rc == 0);
    CHECK(mq_parse(pong, 2, &p) == 2 && p.type == MQ_PINGRESP);
    CHECK(mq_parse(ack, 3, &p) == 0);                       /* short */
    CHECK(mq_parse(ack, 1, &p) == 0);
    static const uint8_t bad[] = { 0x20,3,0,0,0 }; CHECK(mq_parse(bad, 5, &p) == -1);
    static const uint8_t q1[] = { 0x32,5,0,1,'a',0,1 }; CHECK(mq_parse(q1, 7, &p) == -1);   /* QoS 1 refused */
    static const uint8_t longlen[] = { 0x30,0xFF,0xFF,0xFF,0xFF,0x7F }; CHECK(mq_parse(longlen, 6, &p) == -1);
    CHECK(mq_connect(b, 10, "cc1", 60) == 0);               /* buffer too small */
    CHECK(mq_publish(b, sizeof b, "t", (const uint8_t *)"x", 200) == 0);
    CHECK(mq_backoff_s(0) == 5 && mq_backoff_s(1) == 10 && mq_backoff_s(2) == 20 && mq_backoff_s(3) == 40 && mq_backoff_s(4) == 60 && mq_backoff_s(99) == 60);
    printf("%d checks, %d failed\n", total, fails);
    return fails != 0;
}
