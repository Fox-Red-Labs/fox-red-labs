/* SPDX-License-Identifier: BSD-3-Clause
 * Copyright (c) 2026 Fox Red Labs. All rights reserved. BSD-3-Clause. */
#include "hl_wled.h"

typedef struct { char *p; size_t left; int over; } buf_t;

static void put(buf_t *b, const char *s)
{
    while (*s) { if (b->left <= 1) { b->over = 1; return; } *b->p++ = *s++; b->left--; }
}

static void putu(buf_t *b, uint32_t v)
{
    char t[11]; int n = 0;
    do { t[n++] = (char)('0' + v % 10u); v /= 10u; } while (v);
    char o[11]; int k = 0;
    while (n) o[k++] = t[--n];
    o[k] = 0;
    put(b, o);
}

static int starts(const char *s, size_t n, const char *w)
{
    size_t i = 0;
    while (w[i]) { if (i >= n || s[i] != w[i]) return 0; i++; }
    return 1;
}

static const char *find(const char *s, const char *end, const char *needle)
{
    size_t nl = 0;
    while (needle[nl]) nl++;
    for (; s + nl <= end; s++) {
        size_t i = 0;
        while (i < nl && s[i] == needle[i]) i++;
        if (i == nl) return s;
    }
    return 0;
}

/* integer value of "key": in [s, end), or -1 when absent. Accepts true and false as 1 and 0. */
static int32_t jint(const char *s, const char *end, const char *key, int *found)
{
    char pat[16]; size_t k = 0;
    pat[k++] = '"';
    for (const char *c = key; *c && k < 12; c++) pat[k++] = *c;
    pat[k++] = '"'; pat[k] = 0;
    const char *p = find(s, end, pat);
    *found = 0;
    if (!p) return 0;
    p += k;
    while (p < end && (*p == ' ' || *p == ':')) p++;
    if (p >= end) return 0;
    if (starts(p, (size_t)(end - p), "true")) { *found = 1; return 1; }
    if (starts(p, (size_t)(end - p), "false")) { *found = 1; return 0; }
    if (*p == '"' && p + 2 < end && p[1] == 't') { *found = 2; return -2; }          /* "on":"t" toggles */
    int neg = 0;
    if (*p == '-') { neg = 1; p++; }
    if (p >= end || *p < '0' || *p > '9') return 0;
    int32_t v = 0;
    while (p < end && *p >= '0' && *p <= '9') { v = v * 10 + (*p - '0'); p++; }
    *found = 1;
    return neg ? -v : v;
}


/* Value of a request header (name includes the colon, lower case) in the header block [req, hdr_end); trims spaces. */
static int header(const char *req, const char *hdr_end, const char *name, const char **val, size_t *vlen)
{
    const char *p = req;
    while (p < hdr_end && *p != '\n') p++;                 /* skip the request line */
    while (p < hdr_end) {
        p++;                                                /* start of a header line */
        size_t i = 0;
        while (name[i] && p + i < hdr_end && (p[i] | 0x20) == name[i]) i++;
        if (!name[i]) {
            const char *v = p + i, *e = v;
            while (v < hdr_end && (*v == ' ' || *v == '\t')) v++;
            e = v;
            while (e < hdr_end && *e != '\r' && *e != '\n') e++;
            while (e > v && (e[-1] == ' ' || e[-1] == '\t')) e--;
            *val = v; *vlen = (size_t)(e - v);
            return 1;
        }
        while (p < hdr_end && *p != '\n') p++;
    }
    return 0;
}

static int host_ok(const char *v, size_t n, const char *ip)
{
    size_t k = 0;
    while (k < n && v[k] != ':') k++;                       /* drop a port */
    static const char mdns[] = HL_WLED_MDNS_NAME;
    size_t il = 0, ml = sizeof mdns - 1;
    while (ip[il]) il++;
    int ok = k == il, ok2 = k == ml;
    for (size_t i = 0; i < k && (ok || ok2); i++) {
        char c = v[i] >= 'A' && v[i] <= 'Z' ? (char)(v[i] + 32) : v[i];
        if (ok && c != ip[i]) ok = 0;
        if (ok2 && c != mdns[i]) ok2 = 0;
    }
    return ok || ok2;
}

static void state_json(hl_t *h, buf_t *b, int full)
{
    const hl_cfg_t *c = &h->cfg;
    put(b, "{\"on\":"); put(b, c->on ? "true" : "false");
    put(b, ",\"bri\":"); putu(b, ((uint32_t)c->bright * 255u + 50u) / 100u);
    put(b, ",\"transition\":0,\"ps\":-1,\"pl\":-1,\"nl\":{\"on\":false,\"dur\":60,\"mode\":1,\"tbri\":0,\"rem\":-1},\"udpn\":{\"send\":false,\"recv\":false},\"lor\":0,\"mainseg\":0,\"seg\":[{\"id\":0,\"start\":0,\"stop\":");
    putu(b, c->count); put(b, ",\"len\":"); putu(b, c->count);
    put(b, ",\"grp\":1,\"spc\":0,\"of\":0,\"on\":true,\"frz\":false,\"bri\":255,\"cct\":127,\"col\":[[");
    hl_rgb_t col = c->has_color ? c->color : (hl_rgb_t){ 255, 200, 110 };
    putu(b, col.r); put(b, ","); putu(b, col.g); put(b, ","); putu(b, col.b);
    put(b, "],[0,0,0],[0,0,0]],\"fx\":"); putu(b, c->mode);
    put(b, ",\"sx\":"); putu(b, ((uint32_t)c->speed - 10u) * 255u / 390u);
    put(b, ",\"ix\":128,\"pal\":0,\"sel\":true,\"rev\":false,\"mi\":false}]}");
    (void)full;
}

static void eff_json(buf_t *b)
{
    put(b, "[");
    for (unsigned m = 0; m < HL_MODE_N; m++) {
        static const char *const nice[HL_MODE_N] = { "Warm white", "Candy cane", "Twinkle", "Snowfall", "Red and green chase",
            "Rainbow", "Breathe", "Candle", "Countdown", "Party", "Color twinkle", "Green and white flash", "Blue and white flash", "Pink, purple and blue flash", "Palette flash", "Palette stripes", "Palette fade", "Police lights",
            "Shooting star", "Red and green", "Glow", "Starlight", "Embers", "Shimmer", "North Star" };
        put(b, m ? ",\"" : "\""); put(b, nice[m]); put(b, "\"");
    }
    put(b, "]");
}

static void info_json(hl_t *h, buf_t *b, const uint8_t mac[6], const char *ip)
{
    static const char hx[] = "0123456789abcdef";
    put(b, "{\"ver\":\"0.14.4\",\"vid\":2405180,\"cn\":\"Holiday\",\"release\":\"cc35x1-holiday-lights\",\"leds\":{\"count\":");
    putu(b, h->cfg.count); put(b, ",\"pwr\":"); putu(b, hl_current_ma(h));
    put(b, ",\"fps\":30,\"maxpwr\":0,\"maxseg\":1,\"seglc\":[1],\"lc\":1,\"rgbw\":false,\"wv\":0,\"cct\":0},\"str\":false,\"name\":\"Holiday Lights\",\"udpport\":21324,\"live\":");
#ifndef HL_NO_EXT
    put(b, h->ext_live ? "true" : "false");
#else
    put(b, "false");
#endif
    put(b, ",\"liveseg\":-1,\"lm\":\"\",\"lip\":\"\",\"ws\":0,\"fxcount\":"); putu(b, HL_MODE_N);
    put(b, ",\"palcount\":1,\"cpalcount\":0,\"maps\":[{\"id\":0}],\"wifi\":{\"bssid\":\"\",\"rssi\":-50,\"signal\":100,\"channel\":1},\"arch\":\"cc35x1\",\"core\":\"freertos\",\"lwip\":2,\"freeheap\":100000,\"uptime\":0,\"time\":\"\",\"opt\":0,\"brand\":\"WLED\",\"product\":\"FOSS\",\"mac\":\"");
    for (int i = 0; i < 6; i++) { char t[3] = { hx[mac[i] >> 4], hx[mac[i] & 15], 0 }; put(b, t); }
    put(b, "\",\"ip\":\""); put(b, ip); put(b, "\"}");
}

/* Apply a POSTed state document. Returns 1 when something was understood. */
static int apply_state(hl_t *h, const char *body, const char *end)
{
    hl_cfg_t *c = &h->cfg;
    int f, any = 0;
    const char *seg = find(body, end, "\"seg\"");
    const char *top_end = seg ? seg : end;
    int32_t v = jint(body, top_end, "on", &f);
    if (f == 1) { c->on = v ? 1 : 0; any = 1; }
    else if (f == 2) { c->on = !c->on; any = 1; }
    v = jint(body, top_end, "bri", &f);
    if (f == 1 && v >= 0) { c->bright = (uint8_t)(((uint32_t)(v > 255 ? 255 : v) * 100u + 127u) / 255u); any = 1; }
    if (seg) {
        v = jint(seg, end, "fx", &f);
        if (f == 1 && v >= 0 && v < (int32_t)HL_MODE_N) { c->mode = (uint8_t)v; any = 1; }
        v = jint(seg, end, "sx", &f);
        if (f == 1 && v >= 0) { c->speed = (uint16_t)(10u + (uint32_t)(v > 255 ? 255 : v) * 390u / 255u); any = 1; }
        const char *col = find(seg, end, "\"col\"");
        if (col) {
            const char *p = col + 5;
            while (p < end && *p != '[') p++;
            p++;                                           /* the array of colors */
            while (p < end && *p != '[') p++;
            p++;                                           /* the first color */
            int32_t rgbv[3]; int ok = 1;
            for (int i = 0; i < 3 && ok; i++) {
                while (p < end && (*p == ' ' || *p == ',')) p++;
                if (p >= end || *p < '0' || *p > '9') { ok = 0; break; }
                int32_t x = 0;
                while (p < end && *p >= '0' && *p <= '9') { x = x * 10 + (*p - '0'); p++; }
                rgbv[i] = x > 255 ? 255 : x;
            }
            if (ok) { c->color = (hl_rgb_t){ (uint8_t)rgbv[0], (uint8_t)rgbv[1], (uint8_t)rgbv[2] }; c->has_color = 1; any = 1; }
        }
    }
    return any;
}

size_t hl_wled_http(hl_t *h, const char *req, size_t req_len, const uint8_t mac[6], const char *ip, char *out, size_t cap)
{
    char body[2400];
    buf_t jb = { body, sizeof body, 0 };
    const char *end = req + req_len;
    int post = starts(req, req_len, "POST "), get = starts(req, req_len, "GET "), opt = starts(req, req_len, "OPTIONS ");
    const char *path = req + (post ? 5 : get ? 4 : opt ? 8 : 0);
    const char *status = "200 OK", *ctype = "application/json";
    int has_body = 1;

    if (!(post || get || opt)) { status = "400 Bad Request"; put(&jb, "{\"error\":\"bad request\"}"); }
    else if (opt) { status = "204 No Content"; has_body = 0; }
    else {
        /* the path ends at the first space */
        size_t pl = 0;
        while (path + pl < end && path[pl] != ' ' && path[pl] != '?' && path[pl] != '\r') pl++;
        const char *hdr_end = find(req, end, "\r\n\r\n");
        const char *pbody = hdr_end ? hdr_end + 4 : end;
        const char *hv; size_t hl_len;
        /* A web page on the LAN (or a rebound DNS name) must not be able to drive the lights: the Host header has to be
         * this device's address or its mDNS name, and a POST has to say it is JSON (a cross-site form cannot). The app and
         * Home Assistant send both. */
        int bad_host = !hdr_end || !header(req, hdr_end, "host:", &hv, &hl_len) || !host_ok(hv, hl_len, ip);
        int bad_type = post && (!hdr_end || !header(req, hdr_end, "content-type:", &hv, &hl_len) ||
                                !starts(hv, hl_len, "application/json"));
        if (bad_host) { status = "403 Forbidden"; put(&jb, "{\"error\":\"host not allowed\"}"); goto reply; }
        if (bad_type) { status = "415 Unsupported Media Type"; put(&jb, "{\"error\":\"content type must be application/json\"}"); goto reply; }
        #define IS(p) (pl == sizeof(p) - 1 && starts(path, pl, p))
        if (post && (IS("/json/state") || IS("/json"))) {
            const char *seg = pbody;
            if (IS("/json")) { const char *st = find(pbody, end, "\"state\""); if (st) seg = st; }
            if (apply_state(h, seg, end)) put(&jb, "{\"success\":true}");
            else { status = "400 Bad Request"; put(&jb, "{\"error\":\"nothing recognised in the state\"}"); }
        } else if (get && IS("/json/state")) state_json(h, &jb, 1);
        else if (get && IS("/json/info")) info_json(h, &jb, mac, ip);
        else if (get && IS("/json/eff")) eff_json(&jb);
        else if (get && IS("/json/pal")) put(&jb, "[\"Default\"]");
        else if (get && IS("/json/si")) { put(&jb, "{\"state\":"); state_json(h, &jb, 1); put(&jb, ",\"info\":"); info_json(h, &jb, mac, ip); put(&jb, "}"); }
        else if (get && IS("/json")) {
            put(&jb, "{\"state\":"); state_json(h, &jb, 1); put(&jb, ",\"info\":"); info_json(h, &jb, mac, ip);
            put(&jb, ",\"effects\":"); eff_json(&jb); put(&jb, ",\"palettes\":[\"Default\"]}");
        } else if (get && (pl == 1 || IS("/index.htm"))) {
            ctype = "text/plain";
            put(&jb, "Holiday Lights, WLED-compatible JSON API: GET /json/state, /json/info, /json/si, /json/eff; POST /json/state\n");
        } else { status = "404 Not Found"; put(&jb, "{\"error\":\"not found\"}"); }
        #undef IS
    }
reply:
    if (jb.over) return 0;
    *jb.p = 0;
    size_t blen = (size_t)(jb.p - body);
    buf_t ob = { out, cap, 0 };
    put(&ob, "HTTP/1.1 "); put(&ob, status);
    put(&ob, "\r\nContent-Type: "); put(&ob, ctype);
    put(&ob, "\r\nConnection: close\r\nContent-Length: ");
    putu(&ob, has_body ? (uint32_t)blen : 0u);
    put(&ob, "\r\n\r\n");
    if (has_body) put(&ob, body);
    if (ob.over || ob.left < 1) return 0;
    *ob.p = 0;
    return (size_t)(ob.p - out);
}

#ifndef HL_NO_EXT
int hl_ddp_packet(hl_t *h, const uint8_t *p, size_t len, uint32_t now_ms)
{
    if (len < 10u || (p[0] & 0xC0u) != 0x40u) return -1;                       /* version 1 */
    if (p[0] & 0x06u) return -1;                                               /* reply or query flags: not pixel data */
    size_t hdr = (p[0] & 0x10u) ? 14u : 10u;                                   /* a timecode adds 4 bytes */
    if (len < hdr) return -1;
    uint32_t off = ((uint32_t)p[4] << 24) | ((uint32_t)p[5] << 16) | ((uint32_t)p[6] << 8) | p[7];
    uint32_t dl = ((uint32_t)p[8] << 8) | p[9];
    if (dl > len - hdr) dl = (uint32_t)(len - hdr);
    hl_ext_write(h, off, p + hdr, dl, now_ms);
    return (int)dl;
}
#endif
