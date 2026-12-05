/* SPDX-License-Identifier: BSD-3-Clause
 * Copyright (c) 2026 Fox Red Labs. All rights reserved. BSD-3-Clause.
 *
 * Holiday lights on the LP-EM-CC35X1: the show engine, a WLED-compatible JSON API over HTTP (TCP port 80) and DDP
 * (UDP port 4048) from xLights, all on lwIP sockets of TI's SimpleLink Wi-Fi SDK. Called by build.sh's patched copy
 * of TI's mqtt_client demo once the board has an IP address. Pixels leave on SPI (CONFIG_SPI_LED, MOSI = BoosterPack
 * J2 pin 15) with the WS2812 encoding of hl_ws2812.c.
 */
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <ti/drivers/SPI.h>
#include "ti_drivers_config.h"
#include "FreeRTOS.h"
#include "task.h"
#include "lwip/sockets.h"
#include "lwip/netif.h"
#include "uart_term.h"
#include "hl.h"
#include "hl_wled.h"
#include "hl_ws2812.h"

#define FRAME_MS 33u
#define SPI_BIT_RATE 2285714u          /* 3 SPI bits per LED bit: 0.4375 us each, the G3507's setting; to check with a scope */
#define HTTP_BUF 1100u

static hl_t show;
static pthread_mutex_t lock;
static uint8_t frame[HL_WS_FRAME_BYTES(HL_MAX_PIXELS)];
static char ip_text[16] = "0.0.0.0";

static uint32_t now_ms(void) { return (uint32_t)xTaskGetTickCount() * portTICK_PERIOD_MS; }

static void *render_thread(void *arg)
{
    (void)arg;
    SPI_Params sp;
    SPI_Params_init(&sp);
    sp.bitRate = SPI_BIT_RATE;
    sp.frameFormat = SPI_POL0_PHA0;
    sp.dataSize = 8;
    SPI_Handle spi = SPI_open(CONFIG_SPI_LED, &sp);
    if (!spi) UART_PRINT("holiday: SPI_open failed, no pixels will be sent\r\n");
    for (;;) {
        pthread_mutex_lock(&lock);
        hl_render(&show, now_ms());
        unsigned n = show.cfg.count;
        hl_ws2812_encode(show.px, n, show.cfg.order, frame);
        pthread_mutex_unlock(&lock);
        if (spi) {
            SPI_Transaction t;
            memset(&t, 0, sizeof t);
            t.count = HL_WS_FRAME_BYTES(n);
            t.txBuf = frame;
            SPI_transfer(spi, &t);
        }
        vTaskDelay(pdMS_TO_TICKS(FRAME_MS));
    }
    return NULL;
}

static void *ddp_thread(void *arg)
{
    (void)arg;
    int s = lwip_socket(AF_INET, SOCK_DGRAM, 0);
    struct sockaddr_in a;
    memset(&a, 0, sizeof a);
    a.sin_family = AF_INET; a.sin_port = lwip_htons(4048); a.sin_addr.s_addr = lwip_htonl(INADDR_ANY);
    if (s < 0 || lwip_bind(s, (struct sockaddr *)&a, sizeof a) < 0) { UART_PRINT("holiday: DDP bind failed\r\n"); return NULL; }
    static uint8_t pkt[1500];
    for (;;) {
        int n = lwip_recv(s, pkt, sizeof pkt, 0);
        if (n > 0) {
            pthread_mutex_lock(&lock);
            hl_ddp_packet(&show, pkt, (size_t)n, now_ms());
            pthread_mutex_unlock(&lock);
        }
    }
}

#define REQ_TIMEOUT_MS 3000u    /* the whole request must arrive within this, however slowly it is sent */
#define RECV_TIMEOUT_S 2        /* one recv() gives up after this */

/* Reads one HTTP request: headers, then Content-Length bytes of body. Returns its length, 0 for nothing usable (a
 * stalled or oversize request: too-long headers, a Content-Length that does not fit the buffer, a timeout). */
static int read_request(int c, char *buf, int cap)
{
    struct timeval tv = { RECV_TIMEOUT_S, 0 };
    lwip_setsockopt(c, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
    uint32_t t0 = now_ms();
    int len = 0, need = -1, hdr_len = 0;
    while (len < cap - 1) {
        if ((uint32_t)(now_ms() - t0) > REQ_TIMEOUT_MS) return 0;      /* total deadline */
        int n = lwip_recv(c, buf + len, cap - 1 - len, 0);
        if (n <= 0) return 0;                                           /* timeout, error or close before the end */
        len += n;
        buf[len] = 0;
        if (need < 0) {
            char *he = strstr(buf, "\r\n\r\n");
            if (!he) continue;
            hdr_len = (int)(he + 4 - buf);
            char *p = strstr(buf, "Content-Length:");
            if (!p) p = strstr(buf, "content-length:");
            long cl = p ? atol(p + 15) : 0;
            if (cl < 0 || cl > cap - 1 - hdr_len) return 0;            /* does not fit: refuse before waiting for it */
            need = (int)cl;
        }
        if (len - hdr_len >= need) return len;
    }
    return 0;                                                           /* headers longer than the buffer */
}

static void http_loop(void)
{
    int s = lwip_socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in a;
    memset(&a, 0, sizeof a);
    a.sin_family = AF_INET; a.sin_port = lwip_htons(80); a.sin_addr.s_addr = lwip_htonl(INADDR_ANY);
    if (s < 0 || lwip_bind(s, (struct sockaddr *)&a, sizeof a) < 0 || lwip_listen(s, 2) < 0) {
        UART_PRINT("holiday: HTTP bind failed\r\n");
        return;
    }
    static char req[HTTP_BUF], resp[3200];
    for (;;) {
        int c = lwip_accept(s, NULL, NULL);
        if (c < 0) continue;
        int len = read_request(c, req, sizeof req);
        if (len > 0) {
            uint8_t mac[6] = { 0 };
            if (netif_default && netif_default->hwaddr_len == 6) memcpy(mac, netif_default->hwaddr, 6);
            pthread_mutex_lock(&lock);
            size_t n = hl_wled_http(&show, req, (size_t)len, mac, ip_text, resp, sizeof resp);
            pthread_mutex_unlock(&lock);
            if (n) lwip_send(c, resp, n, 0);
        }
        lwip_close(c);
    }
}

static void spawn(void *(*fn)(void *), int stack)
{
    pthread_t t; pthread_attr_t at; struct sched_param pr;
    pthread_attr_init(&at);
    pr.sched_priority = 2;
    pthread_attr_setschedparam(&at, &pr);
    pthread_attr_setdetachstate(&at, PTHREAD_CREATE_DETACHED);
    pthread_attr_setstacksize(&at, stack);
    pthread_create(&t, &at, fn, NULL);
}

/* ip4 is the board's address as lwIP stores it (first octet in the lowest byte). Never returns. */
void wled_run(uint32_t ip4)
{
    const uint8_t *o = (const uint8_t *)&ip4;
    sprintf(ip_text, "%u.%u.%u.%u", o[0], o[1], o[2], o[3]);
    pthread_mutex_init(&lock, NULL);
    hl_init(&show, 50);
    UART_PRINT("holiday: %s, WLED API on port 80, DDP on UDP 4048\r\n", ip_text);
    spawn(render_thread, 3072);
    spawn(ddp_thread, 3072);
    http_loop();
    for (;;) vTaskDelay(pdMS_TO_TICKS(1000));
}
