// Portable FT8 runner: monitor (STFT waterfall), candidate search, LDPC decode and encode, from third-party/ft8_lib.
// The decode flow follows demo/decode_ft8.c of the library (same thresholds: minimum sync score 10, 140 candidates,
// 25 LDPC iterations). Licence of the library: MIT (third-party/ft8_lib/LICENSE).
#include <string.h>
#include <stdio.h>
#include <ft8/decode.h>
#include <ft8/encode.h>
#include <ft8/message.h>
#include <common/monitor.h>
#include "ft8_run.h"

#ifndef FT8R_RATE
#define FT8R_RATE 4000
#endif
#ifndef FT8R_FMIN
#define FT8R_FMIN 800
#endif
#ifndef FT8R_FMAX
#define FT8R_FMAX 1850
#endif
#ifndef FT8R_TOSR
#define FT8R_TOSR 2
#endif
#ifndef FT8R_FOSR
#define FT8R_FOSR 2
#endif

#define MAX_CANDIDATES 140
#define MIN_SCORE 10
#define LDPC_ITERATIONS 25
#define HASH_SIZE 256

static monitor_t mon;
static ftx_candidate_t cands[MAX_CANDIDATES];
static int ncand;
static ftx_message_t decoded[FT8R_MAX_DECODED];
static ftx_message_t* decoded_slot[FT8R_MAX_DECODED];
static ft8r_result_t results[FT8R_MAX_DECODED];
static int nres;

// callsign hash table, as in the library's demo (for hashed callsigns in messages)
static struct { char callsign[12]; uint32_t hash; } ht[HASH_SIZE];

static void ht_init(void) { memset(ht, 0, sizeof(ht)); }

static void ht_add(const char* callsign, uint32_t hash)
{
    uint16_t hash10 = (hash >> 12) & 0x3FFu;
    int idx = (hash10 * 23) % HASH_SIZE;
    while (ht[idx].callsign[0] != '\0') {
        if (((ht[idx].hash & 0x3FFFFFu) == hash) && (0 == strcmp(ht[idx].callsign, callsign))) {
            ht[idx].hash &= 0x3FFFFFu;
            return;
        }
        idx = (idx + 1) % HASH_SIZE;
    }
    strncpy(ht[idx].callsign, callsign, 11);
    ht[idx].callsign[11] = '\0';
    ht[idx].hash = hash;
}

static bool ht_lookup(ftx_callsign_hash_type_t type, uint32_t hash, char* callsign)
{
    uint8_t shift = (type == FTX_CALLSIGN_HASH_10_BITS) ? 12 : (type == FTX_CALLSIGN_HASH_12_BITS ? 10 : 0);
    uint16_t hash10 = (hash >> (12 - shift)) & 0x3FFu;
    int idx = (hash10 * 23) % HASH_SIZE;
    while (ht[idx].callsign[0] != '\0') {
        if (((ht[idx].hash & 0x3FFFFFu) >> shift) == hash) {
            strcpy(callsign, ht[idx].callsign);
            return true;
        }
        idx = (idx + 1) % HASH_SIZE;
    }
    callsign[0] = '\0';
    return false;
}

static ftx_callsign_hash_interface_t hash_if = { .lookup_hash = ht_lookup, .save_hash = ht_add };

bool ft8r_init(void)
{
    monitor_config_t cfg = {
        .f_min = FT8R_FMIN, .f_max = FT8R_FMAX, .sample_rate = FT8R_RATE,
        .time_osr = FT8R_TOSR, .freq_osr = FT8R_FOSR, .protocol = FTX_PROTOCOL_FT8
    };
    monitor_init(&mon, &cfg);
    return mon.wf.mag != NULL && mon.window != NULL && mon.last_frame != NULL && mon.fft_cfg != NULL;
}

void ft8r_info(ft8r_info_t* o)
{
    o->rate = FT8R_RATE; o->block_size = mon.block_size; o->subblock_size = mon.subblock_size; o->nfft = mon.nfft;
    o->min_bin = mon.min_bin; o->max_bin = mon.max_bin; o->num_bins = mon.wf.num_bins; o->max_blocks = mon.wf.max_blocks;
    o->time_osr = mon.wf.time_osr; o->freq_osr = mon.wf.freq_osr;
    o->waterfall_bytes = (uint32_t)mon.wf.max_blocks * mon.wf.block_stride;
    o->fmin = FT8R_FMIN; o->fmax = FT8R_FMAX;
}

void ft8r_slot_begin(void)
{
    monitor_reset(&mon);
    // the monitor's last_frame carries the previous slot's tail: clear it so every slot starts from silence
    memset(mon.last_frame, 0, (size_t)mon.nfft * sizeof(float));
    ht_init();
    ncand = 0; nres = 0;
    memset(decoded_slot, 0, sizeof(decoded_slot));
}

void ft8r_block(const int16_t* s)
{
    float frame[FT8R_RATE * 160 / 1000];
    for (int i = 0; i < mon.block_size; ++i) frame[i] = (float)s[i] * (1.0f / 32768.0f);
    monitor_process(&mon, frame);
}

int ft8r_num_blocks(void) { return mon.wf.num_blocks; }

int ft8r_find(void)
{
    ncand = ftx_find_candidates(&mon.wf, MAX_CANDIDATES, cands, MIN_SCORE);
    return ncand;
}

int ft8r_decode(void)
{
    nres = 0;
    for (int idx = 0; idx < ncand; ++idx) {
        const ftx_candidate_t* cand = &cands[idx];
        ftx_message_t message;
        ftx_decode_status_t status;
        if (!ftx_decode_candidate(&mon.wf, cand, LDPC_ITERATIONS, &message, &status)) continue;

        int h = message.hash % FT8R_MAX_DECODED;
        bool empty = false, dup = false;
        do {
            if (decoded_slot[h] == NULL) empty = true;
            else if (decoded_slot[h]->hash == message.hash && 0 == memcmp(decoded_slot[h]->payload, message.payload, sizeof(message.payload))) dup = true;
            else h = (h + 1) % FT8R_MAX_DECODED;
        } while (!empty && !dup);
        if (!empty) continue;

        memcpy(&decoded[h], &message, sizeof(message));
        decoded_slot[h] = &decoded[h];

        char text[FTX_MAX_MESSAGE_LENGTH];
        ftx_message_offsets_t offsets;
        if (ftx_message_decode(&message, &hash_if, text, &offsets) != FTX_MESSAGE_RC_OK) continue;
        ft8r_result_t* r = &results[nres++];
        r->freq_hz = (mon.min_bin + cand->freq_offset + (float)cand->freq_sub / mon.wf.freq_osr) / mon.symbol_period;
        r->time_s = (cand->time_offset + (float)cand->time_sub / mon.wf.time_osr) * mon.symbol_period;
        r->score = cand->score;
        strncpy(r->text, text, FT8R_TEXT_LEN - 1);
        r->text[FT8R_TEXT_LEN - 1] = '\0';
    }
    return nres;
}

const ft8r_result_t* ft8r_result(int i) { return (i >= 0 && i < nres) ? &results[i] : NULL; }

bool ft8r_encode(const char* text, uint8_t tones[79])
{
    ftx_message_t msg;
    if (ftx_message_encode(&msg, &hash_if, text) != FTX_MESSAGE_RC_OK) return false;
    ft8_encode(msg.payload, tones);
    return true;
}
