// SPDX-License-Identifier: MIT
// Portable CFNT validation and LZ11 decoder derived from NSUI-Exp-cn.
#include "fontloader.h"
#include <errno.h>
#include <stdlib.h>
#include <string.h>

#define CFNT 0x544e4643u
#define FC_LIMIT (4u * 1024u * 1024u)

const FontLoaderSpec *fontloader_spec(FontLoaderLanguage language) {
    static const FontLoaderSpec hans = {
        "zh-Hans", UINT64_C(0x0004009B00014102), "cbf_zh-Hans-CN.bcfnt.lz"
    };
    return language == FONTLOADER_ZH_HANS ? &hans : NULL;
}

const char *fontloader_status_name(FontLoaderStatus status) {
    static const char *const names[] = {"ok", "unsupported", "bad_options", "mount_failed",
        "open_failed", "read_failed", "bad_header", "bad_size", "out_of_memory",
        "lz11_failed", "invalid_cfnt", "bind_failed"};
    return (unsigned)status < sizeof names / sizeof *names ? names[status] : "unknown";
}

const char *fontloader_source_name(FontLoaderSource source) {
    static const char *const names[] = {"none", "nand", "fallback"};
    return (unsigned)source < sizeof names / sizeof *names ? names[source] : "unknown";
}

static uint32_t HALF(const uint8_t *p) { return p[0] | ((uint32_t)p[1] << 8); }
static uint32_t WORD(const uint8_t *p) { return HALF(p) | (HALF(p+2) << 16); }

typedef struct {
    FILE *stream;
    uint8_t *data;
    size_t capacity;
    size_t pos, end;
} LzInput;

static inline int next_byte(LzInput *in) {
    if (in->pos == in->end) {
        in->end = fread(in->data, 1, in->capacity, in->stream);
        in->pos = 0;
        if (!in->end) return EOF;
    }
    return in->data[in->pos++];
}

// LZ11: use the output itself as the sliding window (including overlap).
static int decode(LzInput *in, uint8_t *dst, uint32_t size) {
    uint32_t pos = 0;
    while (pos < size) {
        int flags = next_byte(in);
        if (flags < 0) return 0;
        for (int mask = 128; mask && pos < size; mask >>= 1) {
            int a = next_byte(in);
            if (a < 0) return 0;
            if (!(flags & mask)) { dst[pos++] = a; continue; }
            uint32_t len = (a >> 4) + 1;
            if (len <= 2) {
                int b = next_byte(in);
                if (b < 0) return 0;
                uint32_t v = ((a & 15) << 8) | b;
                if (len == 2) {
                    int c = next_byte(in);
                    if (c < 0) return 0;
                    v = (v << 8) | c;
                }
                len = (v >> 4) + (len == 1 ? 17 : 273);
                a = v;
            }
            int lo = next_byte(in);
            uint32_t back = ((a & 15) << 8) + lo + 1;
            if (lo < 0 || back > pos || len > size - pos) return 0;
            while (len--) { dst[pos] = dst[pos - back]; pos++; }
        }
    }
    return 1;
}

static int unpack(FILE *stream, uint8_t *dst, uint32_t size, uint32_t preferred,
                  FontLoaderReport *r) {
    // The destination already exists. Never allocate a second font-sized copy.
    uint8_t small[512];
    LzInput in = {stream, small, sizeof small, 0, 0};
    const uint32_t sizes[] = {preferred, 128u<<10, 64u<<10, 32u<<10, 16u<<10};
    for (unsigned i = 0; i < sizeof sizes / sizeof *sizes; ++i) {
        if (i && sizes[i] >= preferred) continue;
        if (sizes[i] <= sizeof small) { in.capacity = sizes[i]; break; }
        uint8_t *p = malloc(sizes[i]);
        if (p) { in.data = p; in.capacity = sizes[i]; break; }
    }
    r->buffer_size = in.capacity;
    int ok = decode(&in, dst, size);
    if (in.data != small) free(in.data);
    return ok;
}

static int valid(const uint8_t *p, uint32_t size) {
    if (!p || size < 128 || size > FC_LIMIT || WORD(p) != CFNT || WORD(p+4) != 0x14feff || WORD(p+8) != 0x3000000 ||
        WORD(p+12) != size || WORD(p+20) != 0x464e4946) return 0;
    // Follow the same block chain as ResFont. Each link points eight bytes
    // past its block header. Only accept the stock FINF/TGLP/CWDH/CMAP layout.
    uint32_t at = 20, blocks = WORD(p+16), width = 0, map = 0, glyphs = 0;
    for (uint32_t i = 0; i < blocks; i++) {
        if (at > size-8 || (at & 3)) return 0;
        uint32_t n = WORD(p+at+4);
        if (n < 8 || n > size-at) return 0;
        const uint8_t *b = p + at;
        if (i == 0) {
            if (n < 32 || WORD(b+16) != at+n+8) return 0;
            width = WORD(b+20);
            map = WORD(b+24);
            if (!width || !map) return 0;
        } else if (i == 1) {
            if (WORD(b) != 0x504c4754 || n < 32) return 0;
            uint32_t sheet = WORD(b+12), sheets = HALF(b+16), off = WORD(b+28);
            uint32_t cols = HALF(b+20), rows = HALF(b+22);
            if (off < at+32 || off > at+n || !sheet || !sheets || sheets > 256 ||
                !cols || !rows || cols > 256 || rows > 256 || sheet > FC_LIMIT ||
                sheets*sheet > at+n-off) return 0;
            glyphs = cols*rows*sheets;
            uint32_t alt = HALF(p+30);
            if (!b[8] || !b[9] || !HALF(b+24) || !HALF(b+26) ||
                (alt != 0xffff && alt >= glyphs)) return 0;
        } else {
            if (n < 16 || HALF(b+10) < HALF(b+8)) return 0;
            uint32_t count = HALF(b+10) - HALF(b+8) + 1;
            if (width) {
                if (WORD(b) != 0x48445743 || width != at+8 ||
                    HALF(b+10) >= glyphs || 16+3*count > n) return 0;
                width = WORD(b+12);
            } else {
                if (WORD(b) != 0x50414d43 || map != at+8 || n < 22) return 0;
                uint32_t method = HALF(b+12), first = HALF(b+20);
                if (method > 2 || (method == 0 && first+count > glyphs) ||
                    (method == 1 && 20+2*count > n) || (method == 2 && 22+4*first > n)) return 0;
                if (method == 1 || method == 2) {
                    uint32_t entries = method == 1 ? count : first;
                    for (uint32_t j = 0; j < entries; j++) {
                        uint32_t index = HALF(b + (method == 1 ? 20+2*j : 24+4*j));
                        if (index != 0xffff && index >= glyphs) return 0;
                    }
                }
                map = WORD(b+16);
            }
        }
        at += n;
    }
    return at == size && blocks >= 4 && !width && !map;
}

FontLoaderData fontloader_load(FILE *in, void *(*alloc)(size_t), void (*release)(void *),
                               const FontLoaderOptions *o, FontLoaderReport *r) {
    FontLoaderReport local;
    if (!r) r = &local;
    *r = (FontLoaderReport){0};
    FontLoaderData empty = {0};
    r->language = o ? o->language : FONTLOADER_ZH_HANS;
    const FontLoaderSpec *spec = fontloader_spec(r->language);
    if (!spec) { r->status = FONTLOADER_UNSUPPORTED; return empty; }
    r->title_id = spec->title_id;
    uint32_t preferred = o && o->buffer_size ? o->buffer_size : FONTLOADER_DEFAULT_BUFFER;
    if (!in || !alloc || !release || preferred > FONTLOADER_MAX_BUFFER) {
        r->status = FONTLOADER_BAD_OPTIONS;
        return empty;
    }
    uint8_t header[16];
    uint32_t n;
    errno = 0;
    if (fread(header, 1, 4, in) != 4) goto short_read;
    int packed = header[0] == 0x11;
    if (packed) {
        n = WORD(header) >> 8;
        if (!n) {
            if (fread(header, 1, 4, in) != 4) goto short_read;
            n = WORD(header);
        }
    } else {
        if (WORD(header) != CFNT) { r->status = FONTLOADER_HEADER_ERROR; return empty; }
        if (fread(header+4, 1, 12, in) != 12) goto short_read;
        n = WORD(header+12);
    }
    r->font_size = n;
    if (n < 128 || n > FC_LIMIT) { r->status = FONTLOADER_SIZE_ERROR; return empty; }
    uint8_t *data = alloc(n);
    if (!data) {
        r->status = FONTLOADER_ALLOC_ERROR;
        r->allocation_result = ENOMEM;
        return empty;
    }
    if (!packed) memcpy(data, header, 16);
    int ok = packed ? unpack(in, data, n, preferred, r) : fread(data+16, 1, n-16, in) == n-16;
    if (ferror(in) || (!packed && !ok)) {
        r->status = FONTLOADER_READ_ERROR;
        if (ferror(in)) r->file_error = errno;
    } else if (!ok) r->status = FONTLOADER_LZ11_ERROR;
    else if (!valid(data, n)) r->status = FONTLOADER_CFNT_ERROR;
    else {
        r->source = FONT_SOURCE_NAND;
        return (FontLoaderData){data, n};
    }
    release(data);
    return empty;
short_read:
    r->status = FONTLOADER_READ_ERROR;
    if (ferror(in)) r->file_error = errno;
    return empty;
}
