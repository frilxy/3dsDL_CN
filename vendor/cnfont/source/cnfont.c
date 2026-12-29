// SPDX-License-Identifier: MIT
// Portable format support, derived from NSUI-Exp-cn v0.1.0-cn-rc.1.
#include "cnfont.h"
#include <string.h>

#define CFNT 0x544e4643u
#define LIMIT (4u * 1024u * 1024u)
#define MAGIC 0x3143534eu /* NSC1 */

static uint32_t HALF(const uint8_t *p) { return p[0] | ((uint32_t)p[1] << 8); }
static uint32_t WORD(const uint8_t *p) { return HALF(p) | (HALF(p+2) << 16); }
static void put(uint8_t *p, uint32_t value) {
    for (unsigned i = 0; i < 4; ++i) p[i] = (uint8_t)(value >> (8*i));
}

// LZ11: use the output itself as the sliding window (including overlap).
static int unpack(FILE *in, uint8_t *dst, uint32_t size) {
    uint32_t pos = 0;
    while (pos < size) {
        int flags = fgetc(in);
        if (flags < 0) return 0;
        for (int mask = 128; mask && pos < size; mask >>= 1) {
            int a = fgetc(in);
            if (a < 0) return 0;
            if (!(flags & mask)) { dst[pos++] = a; continue; }
            uint32_t len = (a >> 4) + 1;
            if (len <= 2) {
                int b = fgetc(in);
                if (b < 0) return 0;
                uint32_t v = ((a & 15) << 8) | b;
                if (len == 2) {
                    int c = fgetc(in);
                    if (c < 0) return 0;
                    v = (v << 8) | c;
                }
                len = (v >> 4) + (len == 1 ? 17 : 273);
                a = v;
            }
            int lo = fgetc(in);
            uint32_t back = ((a & 15) << 8) + lo + 1;
            if (lo < 0 || back > pos || len > size - pos) return 0;
            while (len--) { dst[pos] = dst[pos - back]; pos++; }
        }
    }
    return 1;
}

static uint32_t checksum(const uint8_t *p, uint32_t n) {
    uint32_t v = 2166136261u;
    while (n--) v = (v ^ *p++) * 16777619u;
    return v;
}

static int valid(const uint8_t *p, uint32_t size) {
    if (!p || size < 128 || size > LIMIT || WORD(p) != CFNT || WORD(p+4) != 0x14feff || WORD(p+8) != 0x3000000 ||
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
                !cols || !rows || cols > 256 || rows > 256 || sheet > LIMIT ||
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

static CnFont read_font(const CnFontIO *io, FILE *in, int cached) {
    CnFont empty = {0};
    uint8_t header[16];
    size_t have = 0;
    uint32_t n;
    int packed = 0;
    if (cached) {
        if (fread(header, 1, 12, in) != 12 || WORD(header) != MAGIC) return empty;
        n = WORD(header+4);
    } else {
        if (fread(header, 1, 4, in) != 4) return empty;
        if (WORD(header) == CFNT) {
            if (fread(header+4, 1, 12, in) != 12) return empty;
            have = 16;
            n = WORD(header+12);
        } else if (header[0] == 0x11) {
            packed = 1;
            n = WORD(header) >> 8;
            if (!n) {
                if (fread(header, 1, 4, in) != 4) return empty;
                n = WORD(header);
            }
        } else return empty;
    }
    if (n < 128 || n > LIMIT) return empty;
    uint8_t *data = io->alloc(n);
    if (!data) return empty;
    if (have) memcpy(data, header, have);
    int ok = packed ? unpack(in, data, n) : fread(data+have, 1, n-have, in) == n-have;
    if (!ok || ferror(in) || !valid(data, n) || (cached && checksum(data, n) != WORD(header+8))) {
        io->release(data);
        return empty;
    }
    return (CnFont){data, n, cached ? CNFONT_HIT : CNFONT_VOLATILE};
}

static int store(const char *path, CnFont font) {
    FILE *fp = fopen(path, "wb");
    if (!fp) return 0;
    uint8_t header[12] = {0};
    // An interrupted write has no valid header. Never write relocated pointers.
    int ok = fwrite(header, 1, 12, fp) == 12 &&
             fwrite(font.data, 1, font.size, fp) == font.size && !fflush(fp);
    put(header, MAGIC);
    put(header+4, font.size);
    put(header+8, checksum(font.data, font.size));
    ok = ok && !fseek(fp, 0, SEEK_SET) && fwrite(header, 1, 12, fp) == 12;
    return fclose(fp) == 0 && ok;
}

CnFont cnfont_load(const CnFontIO *io, const char *cache_path) {
    CnFont font = {0};
    if (!io || !io->alloc || !io->release) return font;
    FILE *in = cache_path ? fopen(cache_path, "rb") : NULL;
    if (in) {
        font = read_font(io, in, 1);
        fclose(in);
        if (font.data) return font;
    }
    in = io->open_source ? io->open_source(io->context) : NULL;
    if (!in) return font;
    font = read_font(io, in, 0);
    fclose(in);
    if (font.data && cache_path && store(cache_path, font)) font.source = CNFONT_CREATED;
    return font;
}
