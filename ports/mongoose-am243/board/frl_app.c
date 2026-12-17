// Mongoose on the LP-AM243: device dashboard (HTTP + WebSocket), REST, a 1 MB-class download, a byte-counting TCP sink and an
// MQTT client, all in one FreeRTOS task on top of the SDK's lwIP sockets. Started from the SDK example's apps_init().
#include <kernel/dpl/DebugP.h>
#include <kernel/dpl/ClockP.h>
#include <kernel/dpl/CycleCounterP.h>
#include "FreeRTOS.h"
#include "task.h"
#include "lwip/netif.h"
#include "lwip/ip4_addr.h"
#include "mongoose.h"
#include <sdl/sdl_vtm.h>
#include <sdl/vtm/v0/sdl_vtm_pvt_sensor.h>

#ifndef MQTT_URL
#define MQTT_URL "mqtt://127.0.0.1:1883"
#endif
#define MQTT_TOPIC "frl/am243/status"
#define MG_TASK_STACK_WORDS (16384 / sizeof(StackType_t))

// ---- values the dashboard and REST show -----------------------------------------------------------------------
static uint64_t s_uptime_ms;
static int s_counter, s_temp_mc, s_conns, s_mqtt_sent;
static uint64_t s_rx_bytes;
static char s_ip[16];
static struct mg_mgr s_mgr;
static struct mg_connection *s_mqtt;
static bool s_mqtt_up;
static uint32_t s_t_up_ms;       // tick count when the address appeared
static bool s_first_http;

// mg_random(): no hardware generator is used here; the PMU cycle counter mixed with the tick is enough for connection ids
bool mg_random(void *buf, size_t len) {
  static uint32_t x = 0x9e3779b9u;
  uint8_t *p = (uint8_t *) buf;
  while (len--) {
    x ^= CycleCounterP_getCount32() + xTaskGetTickCount();
    x = x * 1664525u + 1013904223u;
    *p++ = (uint8_t) (x >> 24);
  }
  return true;
}

static int s_temp_code;
static int read_temp_mc(void) {   // sensor 0: ADC code from the VTM status register, converted with the SDK's own table (SDL)
  uint32_t code = *(volatile uint32_t *) 0x00B00308u & 0x3FFu;   // VTM0 CFG1 TMPSENS[0].STAT, DATA_OUT
  int32_t t = 0;
  s_temp_code = (int) code;
  if (SDL_VTM_tsConvADCToTemp((SDL_VTM_adc_code) code, SDL_VTM_INSTANCE_TS_0, &t) != SDL_PASS) return -273000;
  return (int) t;
}

static void refresh(void) {
  s_uptime_ms = mg_millis();
  s_temp_mc = read_temp_mc();
  s_conns = 0;
  for (struct mg_connection *c = s_mgr.conns; c != NULL; c = c->next) s_conns++;
}

static bool board_fn(enum mg_dash_op op, struct mg_dash_user *u) {
  (void) u;
  if (op == MG_DASH_READ) { refresh(); return true; }
  return false;
}
static struct mg_field s_fields[] = {
    {"uptime_ms", MG_VAL_UINT64, &s_uptime_ms, 0},
    {"counter", MG_VAL_INT, &s_counter, 0},
    {"temp_mc", MG_VAL_INT, &s_temp_mc, 0},
    {"temp_code", MG_VAL_INT, &s_temp_code, 0},
    {"conns", MG_VAL_INT, &s_conns, 0},
    {"rx_bytes", MG_VAL_UINT64, &s_rx_bytes, 0},
    {"mqtt_sent", MG_VAL_INT, &s_mqtt_sent, 0},
    {"ip", MG_VAL_STR, &s_ip, 0},
    {NULL, MG_VAL_INT, NULL, 0},
};
static struct mg_field_set s_set = {"board", s_fields, board_fn, NULL, NULL};
static struct mg_dash s_dash;

// ---- HTTP: our own routes, everything else to the dashboard -----------------------------------------------------
static void http_fn(struct mg_connection *c, int ev, void *ev_data) {
  if (c->data[0] == 'B') {                         // streaming a /api/blob download
    if (ev == MG_EV_POLL || ev == MG_EV_WRITE) {
      uint32_t rem; memcpy(&rem, c->data + 4, 4);
      static uint8_t ramp[2048];                   // byte i of the body is i mod 256
      if (ramp[1] == 0) for (int i = 0; i < 2048; i++) ramp[i] = (uint8_t) i;
      while (rem > 0 && c->send.len < 6 * 1460) {
        size_t n = rem < sizeof(ramp) ? rem : sizeof(ramp);
        if (!mg_send(c, ramp, n)) break;
        rem -= (uint32_t) n;
      }
      memcpy(c->data + 4, &rem, 4);
      if (rem == 0) { c->data[0] = 0; }
      return;
    }
  }
  if (ev == MG_EV_HTTP_MSG) {
    struct mg_http_message *hm = (struct mg_http_message *) ev_data;
    if (!s_first_http) { s_first_http = true; DebugP_log("FRL_MG first_http_ms=%u after_ip_ms=%u\r\n", (unsigned) mg_millis(), (unsigned) (mg_millis() - s_t_up_ms)); }
    if (mg_match(hm->uri, mg_str("/api/blob"), NULL)) {
      long n = 1048576; char tmp[16] = {0};   // default 1 MiB
      if (mg_http_get_var(&hm->query, "n", tmp, sizeof(tmp)) > 0) n = strtol(tmp, NULL, 10);
      if (n < 0) n = 0;
      if (n > 8 * 1048576L) n = 8 * 1048576L;
      mg_printf(c, "HTTP/1.1 200 OK\r\nContent-Type: application/octet-stream\r\nContent-Length: %ld\r\n\r\n", n);
      uint32_t rem = (uint32_t) n;
      c->data[0] = 'B'; memcpy(c->data + 4, &rem, 4);
      return;
    }
    if (mg_match(hm->uri, mg_str("/api/status"), NULL)) {  // flat JSON of the live values
      refresh();
      mg_http_reply(c, 200, "Content-Type: application/json\r\n",
                    "{\"uptime_ms\":%llu,\"counter\":%d,\"temp_mc\":%d,\"temp_code\":%d,\"rx_bytes\":%llu,\"mqtt_sent\":%d,\"conns\":%d}\n",
                    (unsigned long long) s_uptime_ms, s_counter, s_temp_mc, s_temp_code, (unsigned long long) s_rx_bytes, s_mqtt_sent, s_conns);
      return;
    }
  }
  mg_dash_ev_handler(c, ev, ev_data);
}

void mg_dash_init(struct mg_mgr *mgr) {
  MG_DASH_ADD_FIELD_SET(&s_dash, &s_set);
  mg_mem_files = mg_packed_files;
  mg_http_listen(mgr, "http://0.0.0.0:80", http_fn, &s_dash);
}

// ---- TCP sink on 5002: counts what arrives (the receive-side counterpart of the download) ----------------------
static void sink_fn(struct mg_connection *c, int ev, void *ev_data) {
  (void) ev_data;
  if (ev == MG_EV_READ) { s_rx_bytes += c->recv.len; mg_iobuf_del(&c->recv, 0, c->recv.len); }
}

// ---- MQTT -----------------------------------------------------------------------------------------------------
static void mqtt_fn(struct mg_connection *c, int ev, void *ev_data) {
  (void) ev_data;
  if (ev == MG_EV_MQTT_OPEN) { s_mqtt_up = true; DebugP_log("FRL_MG mqtt connected\r\n"); }
  else if (ev == MG_EV_CLOSE) { s_mqtt_up = false; if (s_mqtt == c) s_mqtt = NULL; }
}

static void tick_fn(void *arg) {   // every 500 ms: counter, MQTT publish, one console line every 10 s
  (void) arg;
  s_counter++;
  if (s_mqtt == NULL) {
    struct mg_mqtt_opts o; memset(&o, 0, sizeof(o));
    o.clean = true; o.keepalive = 30; o.client_id = mg_str("am243-mongoose");
    s_mqtt = mg_mqtt_connect(&s_mgr, MQTT_URL, &o, mqtt_fn, NULL);
  } else if (s_mqtt_up) {
    refresh();
    char msg[160];
    int n = mg_snprintf(msg, sizeof(msg), "{\"counter\":%d,\"uptime_ms\":%llu,\"temp_mc\":%d}", s_counter, (unsigned long long) s_uptime_ms, s_temp_mc);
    struct mg_mqtt_opts o; memset(&o, 0, sizeof(o));
    o.topic = mg_str(MQTT_TOPIC); o.message = mg_str_n(msg, (size_t) n); o.qos = 0;
    mg_mqtt_pub(s_mqtt, &o);
    s_mqtt_sent++;
  }
  if (s_counter % 20 == 0) DebugP_log("FRL_MG t=%us counter=%d temp_mc=%d conns=%d rx=%u mqtt_sent=%d ip=%s\r\n", (unsigned) (mg_millis() / 1000), s_counter, s_temp_mc, s_conns, (unsigned) s_rx_bytes, s_mqtt_sent, s_ip);
}

static void mg_task(void *arg) {
  (void) arg;
  const struct netif *ni = NULL;
  for (;;) {                                   // wait for the first interface that holds an address (DHCP)
    for (ni = netif_list; ni != NULL; ni = ni->next)
      if (!ip4_addr_isany_val(*netif_ip4_addr(ni)) && netif_is_up(ni)) break;
    if (ni != NULL) break;
    vTaskDelay(pdMS_TO_TICKS(50));
  }
  s_t_up_ms = (uint32_t) mg_millis();
  snprintf(s_ip, sizeof(s_ip), "%s", ip4addr_ntoa(netif_ip4_addr(ni)));
  DebugP_log("FRL_MG address=%s netif=%d up_ms=%u\r\n", s_ip, (int) ni->num, (unsigned) s_t_up_ms);
  mg_mgr_init(&s_mgr);
  mg_dash_init(&s_mgr);
  mg_listen(&s_mgr, "tcp://0.0.0.0:5002", sink_fn, NULL);
  mg_timer_add(&s_mgr, 500, MG_TIMER_REPEAT, tick_fn, NULL);
  DebugP_log("FRL_MG http=up sink=5002 mqtt=%s\r\n", MQTT_URL);
  for (;;) mg_mgr_poll(&s_mgr, 1);
}

void frl_app_init(void) {
  xTaskCreate(mg_task, "mongoose", MG_TASK_STACK_WORDS, NULL, 5, NULL);
}
