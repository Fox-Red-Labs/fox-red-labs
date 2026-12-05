/*
 * Copyright (c) 2019, Texas Instruments Incorporated
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 *
 * *  Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 *
 * *  Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 *
 * *  Neither the name of Texas Instruments Incorporated nor the names of
 *    its contributors may be used to endorse or promote products derived
 *    from this software without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
 * AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO,
 * THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
 * PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT OWNER OR
 * CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
 * EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
 * PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS;
 * OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY,
 * WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR
 * OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE,
 * EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 */

/*
 * Modified by Fox Red Labs, 2026. Derived from TI's rfPacketRx.c, TI prop_rf examples (SimpleLink F2 SDK 8.33.00.16).
 * The TI copyright and license above are kept as in the original file.
 */
/*
 * Holiday lights gateway for the LP-CC1354P10-1. It passes packets between the radio and the USB serial port and
 * holds no key: the hub (hub/lights_hub.py) signs every command and checks every packet. Contract: link/PROTOCOL.md.
 *
 * Radio: 915 MHz, one fixed channel, 2-GFSK 50 kbps, 25 kHz deviation, sync word 0x930B51DE (TI's default 50 kbps PHY;
 * build.sh sets the frequency in SysConfig). Transmit level GW_TX_DBM, from the radio's own table.
 *
 * Serial, 115200 8N1, one line each way:
 *   in    cmd <hex>          one lights command packet (15 to 54 bytes, first bytes 'H', 2), sent at once
 *   out   pkt N len=L rssi=R status=0xSS data=<hex>     every packet heard; status 0 is a good CRC
 *   out   tx sent len=N ok=1|0                          after a send; ok is the radio's own result
 *   out   tx bad                                        the line was not a lights command packet
 *   out   count ok=.. crc_bad=.. ignored=.. last_rssi=.. dropped=..    about every 14 s, from the radio core (16-bit counters)
 *   out   link tx_ok=.. tx_fail=..                      with each count line
 */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <ti/drivers/rf/RF.h>
#include <ti/drivers/GPIO.h>
#include <ti/drivers/UART2.h>
#include <ti/devices/DeviceFamily.h>
#include DeviceFamily_constructPath(driverlib/rf_prop_mailbox.h)
#include "ti_drivers_config.h"
#include "RFQueue.h"
#include <ti_radio_config.h>

#define MAX_LENGTH          64
#define NUM_DATA_ENTRIES    4
#define NUM_APPENDED_BYTES  3   /* length header byte, RSSI byte, status byte */
#ifndef GW_TX_DBM
#define GW_TX_DBM 10            /* at -5 dBm 2 of 21 commands were lost at one front door; at 10 dBm 0 of 20. Check your region's limit */
#endif
#define CMD_MIN_BYTES 15        /* a command packet: 14 bytes of header and tag around 1 to 40 bytes of text (link/hl_link.h) */
#define CMD_MAX_BYTES 54
#define RAT_PER_MS 4000u        /* the radio timer runs at 4 MHz */

static RF_Object rfObject;
static RF_Handle rfHandle;
static UART2_Handle uart;
static rfc_propRxOutput_t rxStats;
static uint8_t rxDataEntryBuffer[RF_QUEUE_DATA_ENTRY_BUFFER_SIZE(NUM_DATA_ENTRIES, MAX_LENGTH, NUM_APPENDED_BYTES)] __attribute__((aligned(4)));
static dataQueue_t dataQueue;
static RF_CmdHandle rxH = RF_ALLOC_ERROR;

/* packets handed from the RF callback to the main loop */
#define RING 8
static struct { uint16_t len; uint8_t data[MAX_LENGTH + 4]; int8_t rssi; uint8_t status; } ring[RING];
static volatile uint32_t head, tail, dropped;
static uint32_t tx_ok, tx_fail;

static void callback(RF_Handle h, RF_CmdHandle ch, RF_EventMask e)
{
    (void)h; (void)ch;
    if (!(e & RF_EventRxEntryDone)) { return; }
    rfc_dataEntryGeneral_t *entry = RFQueue_getDataEntry();
    uint8_t *p = (uint8_t *)(&entry->data);
    uint16_t len = p[0];
    if (len > MAX_LENGTH) { len = MAX_LENGTH; }
    if (head - tail < RING) {
        uint32_t i = head % RING;
        ring[i].len = len;
        memcpy(ring[i].data, p + 1, len);
        ring[i].rssi = (int8_t)p[1 + len];
        ring[i].status = p[2 + len];
        head++;
    } else { dropped++; }
    GPIO_toggle(CONFIG_GPIO_RLED);
    RFQueue_nextEntry();
}

static void say(const char *s) { size_t n; UART2_write(uart, s, strlen(s), &n); }

/* A cancelled receive leaves TI's RFQueue helper and the radio pointing at different entries, so every (re)start rebuilds the queue. */
static void rx_start(void)
{
    if (rxH != RF_ALLOC_ERROR) { return; }
    RFQueue_defineQueue(&dataQueue, rxDataEntryBuffer, sizeof(rxDataEntryBuffer), NUM_DATA_ENTRIES, MAX_LENGTH + NUM_APPENDED_BYTES);
    RF_cmdPropRx.pQueue = &dataQueue;
    rxH = RF_postCmd(rfHandle, (RF_Op *)&RF_cmdPropRx, RF_PriorityNormal, &callback, RF_EventRxEntryDone);
}
static void rx_stop(void)
{
    if (rxH != RF_ALLOC_ERROR) { RF_cancelCmd(rfHandle, rxH, 0); RF_pendCmd(rfHandle, rxH, 0); rxH = RF_ALLOC_ERROR; }
}

/* Send one command packet now, then listen again. 1 when the radio reports the transmit done. */
static uint8_t txbuf[MAX_LENGTH];
static int send_raw(const uint8_t *b, uint32_t n)
{
    memcpy(txbuf, b, n);
    RF_cmdPropTx.pPkt = txbuf; RF_cmdPropTx.pktLen = (uint8_t)n; RF_cmdPropTx.startTrigger.triggerType = TRIG_NOW;
    rx_stop();
    RF_EventMask r = RF_runCmd(rfHandle, (RF_Op *)&RF_cmdPropTx, RF_PriorityNormal, NULL, 0);
    int ok = (r & RF_EventLastCmdDone) && ((volatile RF_Op *)&RF_cmdPropTx)->status == PROP_DONE_OK;
    rx_start();
    return ok;
}

static int hexv(char c) { return c >= '0' && c <= '9' ? c - '0' : (c | 32) >= 'a' && (c | 32) <= 'f' ? (c | 32) - 'a' + 10 : -1; }
static char line[128]; static unsigned lpos;      /* "cmd " plus 108 hex digits */
static int getline_(void)
{
    char c; size_t n;
    while (UART2_read(uart, &c, 1, &n) == UART2_STATUS_SUCCESS && n == 1) {
        if (c == '\r' || c == '\n') { if (lpos) { line[lpos] = 0; lpos = 0; return 1; } continue; }
        if (lpos < sizeof line - 1) { line[lpos++] = c; }
    }
    return 0;
}
static void command(char *out, size_t outn)
{
    if (strncmp(line, "cmd ", 4) != 0) { return; }
    const char *a = line + 4;
    uint8_t raw[CMD_MAX_BYTES]; size_t hn = strlen(a);
    int good = hn % 2 == 0 && hn >= 2 * CMD_MIN_BYTES && hn <= 2 * CMD_MAX_BYTES;
    for (size_t i = 0; good && i < hn / 2; i++) { int h = hexv(a[2 * i]), l = hexv(a[2 * i + 1]); if (h < 0 || l < 0) { good = 0; } else { raw[i] = (uint8_t)(h << 4 | l); } }
    if (!good || raw[0] != 'H' || raw[1] != 2) { say("tx bad\r\n"); return; }
    int sent = send_raw(raw, (uint32_t)(hn / 2)); if (sent) { tx_ok++; } else { tx_fail++; }
    snprintf(out, outn, "tx sent len=%u ok=%d\r\n", (unsigned)(hn / 2), sent); say(out);
}

void *mainThread(void *arg0)
{
    (void)arg0;
    char reply[96], out[2 * MAX_LENGTH + 120];
    UART2_Params up; UART2_Params_init(&up); up.baudRate = 115200; up.readMode = UART2_Mode_NONBLOCKING;
    uart = UART2_open(CONFIG_UART2_0, &up);
    GPIO_setConfig(CONFIG_GPIO_RLED, GPIO_CFG_OUT_STD | GPIO_CFG_OUT_LOW);
    say("\r\nlights gateway: CC1354P10 listening at 915 MHz, 50 kbps 2-GFSK, sync 0x930B51DE\r\n");

    if (RFQueue_defineQueue(&dataQueue, rxDataEntryBuffer, sizeof(rxDataEntryBuffer), NUM_DATA_ENTRIES, MAX_LENGTH + NUM_APPENDED_BYTES)) {
        say("queue setup failed\r\n"); while (1) { }
    }
    RF_cmdPropRx.pQueue = &dataQueue;
    RF_cmdPropRx.pOutput = (uint8_t *)&rxStats;
    RF_cmdPropRx.rxConf.bAutoFlushIgnored = 1;
    RF_cmdPropRx.rxConf.bAutoFlushCrcErr = 0;   /* keep CRC failures: they show a format mismatch */
    RF_cmdPropRx.rxConf.bIncludeHdr = 1;
    RF_cmdPropRx.rxConf.bAppendRssi = 1;
    RF_cmdPropRx.rxConf.bAppendStatus = 1;
    RF_cmdPropRx.maxPktLen = MAX_LENGTH;
    RF_cmdPropRx.pktConf.bRepeatOk = 1;
    RF_cmdPropRx.pktConf.bRepeatNok = 1;

    RF_Params rfParams; RF_Params_init(&rfParams);
    rfHandle = RF_open(&rfObject, &RF_prop, (RF_RadioSetup *)&RF_cmdPropRadioDivSetup, &rfParams);
    RF_postCmd(rfHandle, (RF_Op *)&RF_cmdFs, RF_PriorityNormal, NULL, 0);
    RF_setTxPower(rfHandle, RF_TxPowerTable_findValue(txPowerTable, GW_TX_DBM));
    rxH = RF_postCmd(rfHandle, (RF_Op *)&RF_cmdPropRx, RF_PriorityNormal, &callback, RF_EventRxEntryDone);

    uint32_t n = 0, last = RF_getCurrentTime();
    for (;;) {
        if (getline_()) { command(reply, sizeof reply); }
        while (tail != head) {
            uint32_t i = tail % RING;
            int k = snprintf(out, sizeof out, "pkt %lu len=%u rssi=%d status=0x%02x data=", (unsigned long)++n, ring[i].len, ring[i].rssi, ring[i].status);
            for (uint16_t b = 0; b < ring[i].len && k < (int)sizeof out - 4; b++) { k += snprintf(out + k, sizeof out - k, "%02x", ring[i].data[b]); }
            snprintf(out + k, sizeof out - k, "\r\n");
            say(out);
            tail++;
        }
        if (RF_getCurrentTime() - last >= 14u * 1000u * RAT_PER_MS) {
            last = RF_getCurrentTime();
            snprintf(out, sizeof out, "count ok=%u crc_bad=%u ignored=%u last_rssi=%d dropped=%lu\r\n",
                     rxStats.nRxOk, rxStats.nRxNok, rxStats.nRxIgnored, rxStats.lastRssi, (unsigned long)dropped);
            say(out);
            snprintf(out, sizeof out, "link tx_ok=%lu tx_fail=%lu\r\n", (unsigned long)tx_ok, (unsigned long)tx_fail);
            say(out);
        }
    }
}
