/* SPDX-License-Identifier: BSD-3-Clause
 * MQTT 3.1.1 packet build and parse, QoS 0 only, no board headers. */
#ifndef MQTT_CORE_H
#define MQTT_CORE_H
#include <stddef.h>
#include <stdint.h>
enum { MQ_CONNACK = 2, MQ_PUBLISH = 3, MQ_SUBACK = 9, MQ_PINGRESP = 13 };
typedef struct { int type; int rc; const uint8_t *topic; size_t topic_len; const uint8_t *payload; size_t payload_len; } mq_pkt_t;
/* Each builder returns the packet length, or 0 if cap is too small or an argument is too long (under 128 bytes of body). */
size_t mq_connect(uint8_t *b, size_t cap, const char *client_id, uint16_t keepalive_s);
size_t mq_publish(uint8_t *b, size_t cap, const char *topic, const uint8_t *payload, size_t len);
size_t mq_subscribe(uint8_t *b, size_t cap, uint16_t packet_id, const char *topic);
size_t mq_pingreq(uint8_t *b, size_t cap);
size_t mq_disconnect(uint8_t *b, size_t cap);
/* Parses one packet at b. Returns bytes used, 0 if more bytes are needed, -1 if malformed. */
int mq_parse(const uint8_t *b, size_t n, mq_pkt_t *out);
/* Seconds to wait before reconnect attempt number attempt (0 is the first retry): 5, 10, 20, 40, then 60. */
uint32_t mq_backoff_s(unsigned attempt);
#endif
