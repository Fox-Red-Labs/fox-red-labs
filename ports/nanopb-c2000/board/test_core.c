/* nanopb wire-format checks, the same source on the Mac and on the LAUNCHXL-F2800137.
 * Every message is built in C, encoded, compared with the bytes Google's protobuf library made (board/vectors.h), decoded
 * back from those bytes and compared field by field, and encoded again. Output lines (identical on both machines):
 *   ENC <name> <length> <hex octets>      DEC <name> <every field>      REJECT <name>: <nanopb error text>
 *   ok   <check> / FAIL <check>           NANOPB CHECK: PASS (N checks passed, 0 failed)
 * Only stdint types, no printf: 64-bit values are written as hex by hand, so the text cannot differ between the two compilers. */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include "pb_encode.h"
#include "pb_decode.h"
#include "stress.pb.h"
#include "vectors.h"
#include "test_core.h"

/* ---- text output: to the console, or into a buffer while a dump is being compared ---- */
static char *sink; static unsigned sink_n;
static void oc(char c) { if (sink) { if (sink_n < 1500u) { sink[sink_n++] = c; } } else plat_putc(c); }
static void os(const char *s) { while (*s) oc(*s++); }
static void ohex(uint64_t v, unsigned digits) { while (digits) { unsigned d = (unsigned)((v >> (4u * (digits - 1u))) & 0xFu); oc((char)(d < 10u ? '0' + d : 'A' + d - 10u)); digits--; } }
static void ou(unsigned long v) { char b[12]; unsigned n = 0; do { b[n++] = (char)('0' + (unsigned)(v % 10u)); v /= 10u; } while (v); while (n) oc(b[--n]); }
static void osd(long v) { if (v < 0) { oc('-'); ou((unsigned long)(-(v + 1)) + 1u); } else ou((unsigned long)v); }
static void ostr(const char *s, size_t cap) {   /* a C string, non-ASCII as \xHH, at most cap octets */
    size_t i; oc('"');
    for (i = 0; i < cap && s[i]; i++) { unsigned c = (unsigned)s[i] & 0xFFu; if (c >= 32u && c < 127u && c != '"' && c != '\\') oc((char)c); else { os("\\x"); ohex(c, 2); } }
    oc('"');
}
static void fld(const char *n) { oc(' '); os(n); oc('='); }
#define F_U(n, v) do { fld(n); ou((unsigned long)(v)); } while (0)
#define F_S(n, v) do { fld(n); osd((long)(v)); } while (0)
#define F_X64(n, v) do { fld(n); os("0x"); ohex((uint64_t)(v), 16); } while (0)
#define F_X32(n, v) do { fld(n); os("0x"); ohex((uint64_t)(v), 8); } while (0)
static uint32_t f32bits(float f) { uint32_t u; memcpy(&u, &f, sizeof u); return u; }
static uint64_t f64bits(double d) { uint64_t u; memcpy(&u, &d, sizeof u); return u; }
#define F_FL(n, v) do { fld(n); os("bits 0x"); ohex(f32bits(v), 8); } while (0)
#define F_DB(n, v) do { fld(n); os("bits 0x"); ohex(f64bits(v), 16); } while (0)

/* ---- check bookkeeping ---- */
static unsigned nPass, nFail;
static void chk(const char *what, const char *name, bool ok) {
    if (ok) nPass++; else nFail++;
    os(ok ? "ok   " : "FAIL "); os(what); oc(' '); os(name); oc('\n');
}

/* ---- dumps, one per message ---- */
static void dump_ints(const void *p) { const frl_Ints *m = (const frl_Ints *)p;
    F_U("u32", m->u32); F_S("i32", m->i32); F_X64("u64", m->u64); F_X64("i64", m->i64); F_S("s32", m->s32); F_X64("s64", m->s64); F_U("flag", m->flag); F_S("color", m->color); }
static void dump_fixeds(const void *p) { const frl_Fixeds *m = (const frl_Fixeds *)p;
    F_X32("f32", m->f32); F_X32("sf32", m->sf32); F_X64("f64", m->f64); F_X64("sf64", m->sf64); F_FL("fl", m->fl); F_DB("db", m->db); }
static void dump_texts(const void *p) { const frl_Texts *m = (const frl_Texts *)p; size_t i;
    fld("name"); ostr(m->name, sizeof m->name); fld("blob"); ou(m->blob.size); oc(':'); for (i = 0; i < m->blob.size; i++) ohex(m->blob.bytes[i] & 0xFFu, 2);
    fld("note"); ostr(m->note, sizeof m->note); }
static void dump_inner(const frl_Inner *m) { F_U("id", m->id); fld("tag"); ostr(m->tag, sizeof m->tag); }
static void dump_lists(const void *p) { const frl_Lists *m = (const frl_Lists *)p; size_t i;
    fld("u"); for (i = 0; i < m->packed_u_count; i++) { ou(m->packed_u[i]); oc(','); }
    fld("s"); for (i = 0; i < m->packed_s_count; i++) { osd(m->packed_s[i]); oc(','); }
    fld("f"); for (i = 0; i < m->packed_f_count; i++) { ohex(m->packed_f[i], 8); oc(','); }
    fld("d"); for (i = 0; i < m->packed_d_count; i++) { ohex(f64bits(m->packed_d[i]), 16); oc(','); }
    fld("names"); for (i = 0; i < m->names_count; i++) { ostr(m->names[i], sizeof m->names[i]); oc(','); }
    fld("items"); for (i = 0; i < m->items_count; i++) { oc('{'); dump_inner(&m->items[i]); os(" },"); } }
static void dump_nest(const void *p) { const frl_Nest *m = (const frl_Nest *)p;
    F_U("seq", m->seq); F_U("has_inner", m->has_inner); if (m->has_inner) { oc('{'); dump_inner(&m->inner); os(" }"); }
    F_U("which", m->which_choice);
    switch (m->which_choice) {
        case frl_Nest_num_tag: F_U("num", m->choice.num); break;
        case frl_Nest_text_tag: fld("text"); ostr(m->choice.text, sizeof m->choice.text); break;
        case frl_Nest_other_tag: oc('{'); dump_inner(&m->choice.other); os(" }"); break;
        case frl_Nest_fx_tag: dump_fixeds(&m->choice.fx); break;
        default: break; }
    F_U("has_opt", m->has_opt); F_S("opt", m->opt); }
static void dump_big(const void *p) { const frl_Big *m = (const frl_Big *)p; size_t i; unsigned long sum = 0;
    F_U("head", m->head); for (i = 0; i < m->body.size; i++) sum += (m->body.bytes[i] & 0xFFu) * (1u + (i % 251u));
    F_U("body_len", m->body.size); F_U("body_sum", sum); fld("body0"); for (i = 0; i < 4 && i < m->body.size; i++) ohex(m->body.bytes[i] & 0xFFu, 2);
    fld("line_len"); ou(strlen(m->line)); fld("line_end"); ostr(m->line + (strlen(m->line) > 8 ? strlen(m->line) - 8 : 0), 8); F_U("tail", m->tail); }
static void dump_small(const void *p) { const frl_Small *m = (const frl_Small *)p; F_U("narrow", m->narrow); F_U("half", m->half); }

/* ---- one case: encode, compare with the reference bytes, decode the reference, compare, encode again ---- */
static pb_byte_t obuf[700];
static char dbuf_a[1520], dbuf_b[1520];
static unsigned dump_to(char *b, void (*dump)(const void *), const void *m) { sink = b; sink_n = 0; dump(m); sink = 0; b[sink_n] = 0; return sink_n; }
static void run_case(const char *name, const pb_msgdesc_t *d, const void *src, void *dst, size_t dstsize, void (*dump)(const void *), const unsigned char *ref, size_t reflen) {
    pb_ostream_t o = pb_ostream_from_buffer(obuf, sizeof obuf);
    size_t i, n = 0; bool ok; pb_istream_t is;
    ok = pb_encode(&o, d, src); n = o.bytes_written;
    os("ENC "); os(name); oc(' '); ou(n); oc(' '); for (i = 0; i < n; i++) ohex(obuf[i] & 0xFFu, 2); oc('\n');
    chk("encode returns true:", name, ok);
    chk("encoded bytes equal Google protobuf:", name, ok && n == reflen && memcmp(obuf, ref, reflen * sizeof(unsigned char)) == 0);
    { size_t sz = 0; chk("pb_get_encoded_size equals length:", name, pb_get_encoded_size(&sz, d, src) && sz == reflen); }
    memset(dst, 0, dstsize);
    is = pb_istream_from_buffer((const pb_byte_t *)ref, reflen);
    ok = pb_decode(&is, d, dst);
    os("DEC "); os(name); dump(dst); oc('\n');
    chk("decode of the reference bytes succeeds:", name, ok);
    dump_to(dbuf_a, dump, dst); dump_to(dbuf_b, dump, src);
    chk("decoded fields equal the source values:", name, ok && strcmp(dbuf_a, dbuf_b) == 0);
    { pb_ostream_t o2 = pb_ostream_from_buffer(obuf, sizeof obuf);
      bool e2 = pb_encode(&o2, d, dst);
      chk("decode then encode gives the same bytes:", name, e2 && o2.bytes_written == reflen && memcmp(obuf, ref, reflen * sizeof(unsigned char)) == 0); }
}
#define CASE(T, name, desc, dumpf) run_case(#name, &desc, &src_##T, &dst_##T, sizeof dst_##T, dumpf, v_##name, V_##name##_LEN)

static frl_Ints src_Ints, dst_Ints; static frl_Fixeds src_Fixeds, dst_Fixeds; static frl_Texts src_Texts, dst_Texts;
static frl_Lists src_Lists, dst_Lists; static frl_Nest src_Nest, dst_Nest; static frl_Big src_Big, dst_Big; static frl_Small src_Small, dst_Small;

static void set_ints(uint32_t u32, int32_t i32, uint64_t u64, int64_t i64, int32_t s32, int64_t s64, bool flag, frl_Color c) {
    memset(&src_Ints, 0, sizeof src_Ints); src_Ints.u32 = u32; src_Ints.i32 = i32; src_Ints.u64 = u64; src_Ints.i64 = i64; src_Ints.s32 = s32; src_Ints.s64 = s64; src_Ints.flag = flag; src_Ints.color = c; }
static void set_fixeds(uint32_t f32, int32_t sf32, uint64_t f64, int64_t sf64, float fl, double db) {
    memset(&src_Fixeds, 0, sizeof src_Fixeds); src_Fixeds.f32 = f32; src_Fixeds.sf32 = sf32; src_Fixeds.f64 = f64; src_Fixeds.sf64 = sf64; src_Fixeds.fl = fl; src_Fixeds.db = db; }
static void set_str(char *dst, size_t cap, const char *s) { size_t i = 0; while (s[i] && i + 1 < cap) { dst[i] = s[i]; i++; } dst[i] = 0; }

static void tests_encode_decode(void) {
    size_t i;
    os("--- varints\n");
    set_ints(0, 0, 0, 0, 0, 0, false, (frl_Color)0); CASE(Ints, ints_zero, frl_Ints_msg, dump_ints);
    set_ints(1, 1, 1, 1, 1, 1, true, frl_Color_COLOR_RED); CASE(Ints, ints_small, frl_Ints_msg, dump_ints);
    set_ints(255, -1, 255, -1, -1, -1, false, (frl_Color)0); CASE(Ints, ints_255, frl_Ints_msg, dump_ints);
    set_ints(256, 256, 256, 256, 256, -256, true, frl_Color_COLOR_BLUE); CASE(Ints, ints_256, frl_Ints_msg, dump_ints);
    set_ints(65535, 65535, 65535, 65535, 65535, -65535, false, frl_Color_COLOR_NEG); CASE(Ints, ints_65535, frl_Ints_msg, dump_ints);
    set_ints(65536, -65536, 65536, -65536, -65536, 65536, true, (frl_Color)0); CASE(Ints, ints_65536, frl_Ints_msg, dump_ints);
    set_ints(4294967295UL, 2147483647L, 4294967295ULL, 2147483647LL, 2147483647L, 2147483647LL, true, (frl_Color)0); CASE(Ints, ints_32bit, frl_Ints_msg, dump_ints);
    set_ints(0x80000000UL, -2147483647L - 1, 0xFFFFFFFFFFFFFFFFULL, -9223372036854775807LL - 1, -2147483647L - 1, 9223372036854775807LL, true, (frl_Color)0); CASE(Ints, ints_64bit_max, frl_Ints_msg, dump_ints);
    set_ints(0x12345678UL, -123456789L, 0x123456789ABCDEF0ULL, -0x123456789ABCDEF0LL, -123456789L, -0x0123456789ABCDEFLL, false, (frl_Color)0); CASE(Ints, ints_64bit_mid, frl_Ints_msg, dump_ints);
    os("--- fixed-width and floating point\n");
    set_fixeds(0x01020304UL, -2, 0x0102030405060708ULL, -3, 1.5f, -2.25); CASE(Fixeds, fixeds_a, frl_Fixeds_msg, dump_fixeds);
    set_fixeds(0xFFFFFFFFUL, -2147483647L - 1, 0xFFFFFFFFFFFFFFFFULL, -9223372036854775807LL - 1, 3.14159274f, 3.141592653589793); CASE(Fixeds, fixeds_b, frl_Fixeds_msg, dump_fixeds);
    set_fixeds(0x80, 256, 0x100, -256, 16777216.0f, 0.1); CASE(Fixeds, fixeds_c, frl_Fixeds_msg, dump_fixeds);
    set_fixeds(1, -1, 1, -1, 1e-30f, 1e300); CASE(Fixeds, fixeds_d, frl_Fixeds_msg, dump_fixeds);
    os("--- strings and bytes\n");
    memset(&src_Texts, 0, sizeof src_Texts); set_str(src_Texts.name, sizeof src_Texts.name, "abc"); set_str(src_Texts.note, sizeof src_Texts.note, "hello");
    { static const unsigned char b[6] = {0, 1, 2, 0xFF, 0x80, 0}; src_Texts.blob.size = 6; for (i = 0; i < 6; i++) src_Texts.blob.bytes[i] = b[i]; }
    CASE(Texts, texts_a, frl_Texts_msg, dump_texts);
    memset(&src_Texts, 0, sizeof src_Texts); for (i = 0; i < 31; i++) src_Texts.name[i] = 'x';
    src_Texts.blob.size = 20; for (i = 0; i < 20; i++) src_Texts.blob.bytes[i] = (pb_byte_t)((i * 13u + 5u) & 0xFFu);
    set_str(src_Texts.note, sizeof src_Texts.note, "caf\303\251 \342\202\254 end nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn");
    CASE(Texts, texts_max, frl_Texts_msg, dump_texts);
    memset(&src_Texts, 0, sizeof src_Texts); CASE(Texts, texts_empty, frl_Texts_msg, dump_texts);
    os("--- repeated fields\n");
    memset(&src_Lists, 0, sizeof src_Lists);
    { static const uint32_t u[8] = {1, 127, 128, 255, 256, 65535, 65536, 4294967295UL}; static const int32_t s[6] = {0, -1, 1, -65536, 2147483647L, -2147483647L - 1};
      static const uint32_t f[4] = {1, 0xFFFFFFFFUL, 0x01020304UL, 0}; static const double dd[3] = {1.0, -0.5, 1e300};
      for (i = 0; i < 8; i++) src_Lists.packed_u[i] = u[i]; src_Lists.packed_u_count = 8;
      for (i = 0; i < 6; i++) src_Lists.packed_s[i] = s[i]; src_Lists.packed_s_count = 6;
      for (i = 0; i < 4; i++) src_Lists.packed_f[i] = f[i]; src_Lists.packed_f_count = 4;
      for (i = 0; i < 3; i++) src_Lists.packed_d[i] = dd[i]; src_Lists.packed_d_count = 3; }
    set_str(src_Lists.names[0], 8, "a"); set_str(src_Lists.names[1], 8, "bb"); set_str(src_Lists.names[2], 8, "ccccccc"); src_Lists.names_count = 3;
    src_Lists.items[0].id = 1; set_str(src_Lists.items[0].tag, 8, "x"); src_Lists.items[1].id = 300; set_str(src_Lists.items[1].tag, 8, "yy"); src_Lists.items_count = 3;
    CASE(Lists, lists_full, frl_Lists_msg, dump_lists);
    memset(&src_Lists, 0, sizeof src_Lists); CASE(Lists, lists_empty, frl_Lists_msg, dump_lists);
    os("--- nested messages, oneof, optional\n");
    memset(&src_Nest, 0, sizeof src_Nest); src_Nest.seq = 70000UL; src_Nest.has_inner = true; src_Nest.inner.id = 5; set_str(src_Nest.inner.tag, 8, "in");
    src_Nest.which_choice = frl_Nest_num_tag; src_Nest.choice.num = 131072UL; src_Nest.has_opt = true; src_Nest.opt = -1; CASE(Nest, nest_num, frl_Nest_msg, dump_nest);
    memset(&src_Nest, 0, sizeof src_Nest); src_Nest.seq = 1; src_Nest.which_choice = frl_Nest_text_tag; set_str(src_Nest.choice.text, sizeof src_Nest.choice.text, "oneof text"); CASE(Nest, nest_text, frl_Nest_msg, dump_nest);
    memset(&src_Nest, 0, sizeof src_Nest); src_Nest.seq = 2; src_Nest.which_choice = frl_Nest_other_tag; src_Nest.choice.other.id = 2; set_str(src_Nest.choice.other.tag, 8, "ot"); CASE(Nest, nest_other, frl_Nest_msg, dump_nest);
    memset(&src_Nest, 0, sizeof src_Nest); src_Nest.seq = 65535; src_Nest.which_choice = frl_Nest_fx_tag; src_Nest.choice.fx.f32 = 7; src_Nest.choice.fx.sf64 = -70000LL; src_Nest.choice.fx.fl = 0.5f;
    src_Nest.has_opt = true; src_Nest.opt = 0; CASE(Nest, nest_fx, frl_Nest_msg, dump_nest);
    memset(&src_Nest, 0, sizeof src_Nest); src_Nest.which_choice = frl_Nest_num_tag; src_Nest.choice.num = 0; CASE(Nest, nest_num_zero, frl_Nest_msg, dump_nest);
    os("--- a message longer than 255 octets\n");
    memset(&src_Big, 0, sizeof src_Big); src_Big.head = 1; src_Big.tail = 65535; src_Big.body.size = 300;
    for (i = 0; i < 300; i++) src_Big.body.bytes[i] = (pb_byte_t)((i * 7u + 3u) & 0xFFu);
    for (i = 0; i < 280; i++) src_Big.line[i] = (char)('A' + (int)(i % 26u));
    CASE(Big, big_300, frl_Big_msg, dump_big);
    os("--- int_size options\n");
    memset(&src_Small, 0, sizeof src_Small); src_Small.narrow = 255; src_Small.half = 65535; CASE(Small, small_max, frl_Small_msg, dump_small);
}

/* ---- malformed input: each must be refused with nanopb's own text; the text is part of the output ---- */
static unsigned char mbuf[400];
static size_t mlen;
static void m_clear(void) { mlen = 0; }
static void m_put(unsigned x) { mbuf[mlen++] = (unsigned char)(x & 0xFFu); }
static void m_rep(unsigned x, unsigned n) { while (n--) m_put(x); }
static void reject(const char *name, const pb_msgdesc_t *d, void *dst, size_t dstsize, const char *expect) {
    pb_istream_t is = pb_istream_from_buffer((const pb_byte_t *)mbuf, mlen);
    bool ok; const char *e;
    memset(dst, 0, dstsize);
    ok = pb_decode(&is, d, dst); e = PB_GET_ERROR(&is);
    os("REJECT "); os(name); os(": "); os(ok ? "(accepted)" : e); oc('\n');
    chk("malformed input refused with the expected text:", name, !ok && strcmp(e, expect) == 0);
}
static void tests_malformed(void) {
    os("--- malformed input\n");
    m_clear(); m_put(0x08); m_put(0x80); reject("varint_cut_off", &frl_Ints_msg, &dst_Ints, sizeof(dst_Ints), "end-of-stream");
    m_clear(); m_put(0x08); m_rep(0x80, 10); m_put(0x01); reject("varint_11_octets", &frl_Ints_msg, &dst_Ints, sizeof(dst_Ints), "varint overflow");
    m_clear(); m_put(0x0A); m_put(0x10); m_put('a'); reject("length_past_end", &frl_Texts_msg, &dst_Texts, sizeof(dst_Texts), "end-of-stream");
    m_clear(); m_put(0x0A); m_put(32); m_rep('n', 32); reject("string_32_into_31", &frl_Texts_msg, &dst_Texts, sizeof(dst_Texts), "string overflow");
    m_clear(); m_put(0x12); m_put(21); m_rep(0xAA, 21); reject("bytes_21_into_20", &frl_Texts_msg, &dst_Texts, sizeof(dst_Texts), "bytes overflow");
    m_clear(); m_put(0x0A); m_put(1); m_put('A'); reject("wire_type_2_for_varint_field", &frl_Ints_msg, &dst_Ints, sizeof(dst_Ints), "wrong wire type");
    m_clear(); m_put(0x0D); m_put(1); m_put(2); m_put(3); reject("fixed32_cut_off", &frl_Fixeds_msg, &dst_Fixeds, sizeof(dst_Fixeds), "end-of-stream");
    m_clear(); m_put(0x19); m_rep(1, 7); reject("fixed64_cut_off", &frl_Fixeds_msg, &dst_Fixeds, sizeof(dst_Fixeds), "end-of-stream");
    m_clear(); m_put(0x0A); m_put(9); m_rep(1, 9); reject("packed_9_into_8", &frl_Lists_msg, &dst_Lists, sizeof(dst_Lists), "array overflow");
    m_clear(); m_put(0x08); m_put(0x80); m_put(0x80); m_put(0x80); m_put(0x80); m_put(0x10); reject("u32_value_2_pow_32", &frl_Ints_msg, &dst_Ints, sizeof(dst_Ints), "integer too large");
    m_clear(); m_put(0x00); reject("tag_zero", &frl_Ints_msg, &dst_Ints, sizeof(dst_Ints), "zero tag");
    m_clear(); m_put(0x12); m_put(10); m_put(0x08); m_put(5); reject("submessage_cut_off", &frl_Nest_msg, &dst_Nest, sizeof(dst_Nest), "parent stream too short");
    m_clear(); m_put(0x10); m_put(0x80); m_put(0x80); m_put(0x04); reject("u16_field_65536", &frl_Small_msg, &dst_Small, sizeof(dst_Small), "integer too large");
    m_clear(); m_put(0x12); m_put(0xAD); m_put(0x02); m_rep(1, 301); reject("bytes_301_into_300", &frl_Big_msg, &dst_Big, sizeof(dst_Big), "bytes overflow");
    m_clear(); m_put(0x1A); m_put(3); m_rep(1, 3); reject("packed_fixed32_3_octets", &frl_Lists_msg, &dst_Lists, sizeof(dst_Lists), "array overflow");
    m_clear(); m_put(0x0A); m_put(0xFF); m_put(0xFF); m_put(0xFF); m_put(0xFF); m_put(0x0F); reject("length_2_pow_32_minus_1", &frl_Texts_msg, &dst_Texts, sizeof(dst_Texts), "size too large");
    /* an unknown field must be skipped, the known one kept */
    m_clear(); m_put(0x08); m_put(0x2A); m_put(0xF8); m_put(0x06); m_put(0x01); m_put(0xC2); m_put(0x06); m_put(0x02); m_put(0xAA); m_put(0xBB);
    { pb_istream_t is = pb_istream_from_buffer((const pb_byte_t *)mbuf, mlen); bool ok = pb_decode(&is, &frl_Ints_msg, &dst_Ints);
      os("SKIP unknown_fields: "); dump_ints(&dst_Ints); oc('\n');
      chk("unknown fields skipped, known field kept:", "unknown_fields", ok && dst_Ints.u32 == 42u); }
}

/* ---- a known difference, reported after the summary and not counted as a pass or a fail ---- */
static void tests_limits(void) {
    pb_istream_t is; bool ok;
    m_clear(); m_put(0x08); m_put(0xAC); m_put(0x02);   /* Small.narrow (int_size IS_8) = 300 */
    memset(&dst_Small, 0, sizeof dst_Small);
    is = pb_istream_from_buffer((const pb_byte_t *)mbuf, mlen);
    ok = pb_decode(&is, &frl_Small_msg, &dst_Small);
    os("LIMIT int_size IS_8 field given 300: "); if (ok) { os("accepted, stored 0x"); ohex(dst_Small.narrow, 4); } else { os("refused: "); os(PB_GET_ERROR(&is)); } oc('\n');
}

/* ---- timing (board only) ---- */
static void tests_timing(void) {
    if (!plat_cycles) return;
    { unsigned i; unsigned long t0, t1, t2; pb_ostream_t o; pb_istream_t is; size_t n;
      n = 0; memset(&src_Lists, 0, sizeof src_Lists);
      is = pb_istream_from_buffer((const pb_byte_t *)v_lists_full, V_lists_full_LEN); pb_decode(&is, &frl_Lists_msg, &src_Lists);
      t0 = plat_cycles();
      for (i = 0; i < 200; i++) { o = pb_ostream_from_buffer(obuf, sizeof obuf); pb_encode(&o, &frl_Lists_msg, &src_Lists); n = o.bytes_written; }
      t1 = plat_cycles();
      for (i = 0; i < 200; i++) { is = pb_istream_from_buffer((const pb_byte_t *)v_lists_full, V_lists_full_LEN); pb_decode(&is, &frl_Lists_msg, &dst_Lists); }
      t2 = plat_cycles();
      os("TIME lists_full "); ou(n); os(" octets: encode_cycles="); ou((t1 - t0) / 200u); os(" decode_cycles="); ou((t2 - t1) / 200u); oc('\n'); }
}

void test_main(void) {
    nPass = nFail = 0;
    tests_encode_decode();
    tests_malformed();
    tests_timing();
    os(nFail ? "NANOPB CHECK: FAIL (" : "NANOPB CHECK: PASS ("); ou(nPass); os(" checks passed, "); ou(nFail); os(" failed)\n");
    tests_limits();
}
