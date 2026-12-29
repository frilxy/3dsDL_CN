// SPDX-License-Identifier: MIT
#include "internal.h"
#include <errno.h>
#include <string.h>

const FontCacheSpec *fontcache_spec(FontCacheLanguage language) {
    static const FontCacheSpec hans = {
        "zh-Hans", UINT64_C(0x0004009B00014102), "cbf_zh-Hans-CN.bcfnt.lz"
    };
    // Keep titles, paths and locale tags together. Never substitute another locale.
    return language == FONTCACHE_ZH_HANS ? &hans : NULL;
}

const char *fontcache_status_name(FontCacheStatus status) {
    static const char *const names[] = {"skip", "ok", "missing", "open_failed", "bad_header",
        "bad_size", "out_of_memory", "read_failed", "lz11_failed", "invalid_cfnt", "bad_crc",
        "write_failed", "wrong_title", "newer_format", "unsupported", "bad_options",
        "mount_failed", "rename_failed"};
    return (unsigned)status < sizeof names / sizeof *names ? names[status] : "unknown";
}

const char *fontcache_source_name(FontCacheSource source) {
    static const char *const names[] = {"none", "cache", "title", "system"};
    return (unsigned)source < sizeof names / sizeof *names ? names[source] : "unknown";
}

// One lookup per byte by default. Tiny builds can retain the 64-byte table.
uint32_t fontcache_crc32(const void *data, size_t n) {
    static const uint32_t table[] = {
#ifdef FONTCACHE_SMALL_CRC
        0,0x1db71064,0x3b6e20c8,0x26d930ac,0x76dc4190,0x6b6b51f4,0x4db26158,0x5005713c,
        0xedb88320,0xf00f9344,0xd6d6a3e8,0xcb61b38c,0x9b64c2b0,0x86d3d2d4,0xa00ae278,0xbdbdf21c
#else
#include "crc32_table.inc"
#endif
    };
    const uint8_t *p = data;
    uint32_t v = UINT32_MAX;
    while (n--) {
        v ^= *p++;
#ifdef FONTCACHE_SMALL_CRC
        v = (v >> 4) ^ table[v & 15];
        v = (v >> 4) ^ table[v & 15];
#else
        v = (v >> 8) ^ table[v & 255];
#endif
    }
    return ~v;
}

static uint32_t le32(const uint8_t *p) {
    return p[0] | (uint32_t)p[1]<<8 | (uint32_t)p[2]<<16 | (uint32_t)p[3]<<24;
}
static void put32(uint8_t *p, uint32_t v) {
    for (unsigned i = 0; i < 4; ++i) p[i] = (uint8_t)(v >> (8*i));
}

static FontCacheStatus header(FILE *f, uint64_t title, uint8_t *h) {
    size_t got = fread(h, 1, FONTCACHE_HEADER_SIZE, f);
    if (ferror(f)) return FONTCACHE_READ_ERROR;
    if (got < 6 || memcmp(h, "3DFC", 4)) return FONTCACHE_HEADER_ERROR;
    unsigned version = h[4] | (unsigned)h[5]<<8;
    if (version > FONTCACHE_FORMAT) return FONTCACHE_NEWER_FORMAT;
    if (got != FONTCACHE_HEADER_SIZE || version != FONTCACHE_FORMAT ||
        h[6] != FONTCACHE_HEADER_SIZE || h[7]) return FONTCACHE_HEADER_ERROR;
    if (le32(h+24) || le32(h+28)) return FONTCACHE_UNSUPPORTED;
    if (le32(h+8) != (uint32_t)title || le32(h+12) != title>>32) return FONTCACHE_WRONG_TITLE;
    uint32_t n = le32(h+16);
    return n >= 128 && n <= FC_LIMIT ? FONTCACHE_OK : FONTCACHE_SIZE_ERROR;
}

static FontCacheData cached(const FontCacheIO *io, FILE *f, const uint8_t *h, FontCacheReport *r) {
    uint32_t n = r->requested = le32(h+16);
    uint8_t *data = io->alloc(n);
    if (!data) r->cache = FONTCACHE_ALLOC_ERROR;
    else if (fread(data, 1, n, f) != n || fgetc(f) != EOF || ferror(f)) r->cache = FONTCACHE_READ_ERROR;
    else if (fontcache_crc32(data, n) != le32(h+20)) r->cache = FONTCACHE_CRC_ERROR;
    else if (!fc_valid(data, n)) r->cache = FONTCACHE_CFNT_ERROR;
    else return (FontCacheData){data, n, FONTCACHE_CACHE};
    if (data) io->release(data);
    return (FontCacheData){0};
}

// Verify the closed temporary file without allocating a second font-sized buffer.
static int staged(const char *tmp, const uint8_t *h, FontCacheData font) {
    FILE *f = fopen(tmp, "wb");
    if (!f) return 0;
    int ok = fwrite(h, 1, FONTCACHE_HEADER_SIZE, f) == FONTCACHE_HEADER_SIZE &&
             fwrite(font.data, 1, font.size, f) == font.size && !fflush(f);
    if (fclose(f) || !ok) return 0;
    f = fopen(tmp, "rb");
    if (!f) return 0;
    uint8_t header_bytes[FONTCACHE_HEADER_SIZE];
    ok = fread(header_bytes, 1, sizeof header_bytes, f) == sizeof header_bytes &&
         !memcmp(header_bytes, h, sizeof header_bytes);
    FcScratch buf;
    fc_scratch_init(&buf);
    for (uint32_t pos = 0; ok && pos < font.size; ) {
        size_t n = font.size-pos;
        if (n > buf.capacity) n = buf.capacity;
        ok = fread(buf.data, 1, n, f) == n && !memcmp(buf.data, font.data+pos, n);
        pos += n;
    }
    fc_scratch_free(&buf);
    ok = ok && fgetc(f) == EOF && !ferror(f);
    return fclose(f) == 0 && ok;
}

// FAT does not reliably support rename over an existing destination.
static FontCacheStatus store(const char *path, const char *tmp, const char *bak,
                             int replace, uint64_t title, FontCacheData font) {
    uint8_t h[FONTCACHE_HEADER_SIZE] = {'3','D','F','C', FONTCACHE_FORMAT,0,FONTCACHE_HEADER_SIZE,0};
    put32(h+8, (uint32_t)title);
    put32(h+12, (uint32_t)(title>>32));
    put32(h+16, font.size);
    put32(h+20, fontcache_crc32(font.data, font.size));
    if (!staged(tmp, h, font)) return FONTCACHE_WRITE_ERROR;
    if (replace) {
        if (remove(bak) && errno != ENOENT) return FONTCACHE_RENAME_ERROR;
        if (rename(path, bak)) return FONTCACHE_RENAME_ERROR;
    }
    if (rename(tmp, path)) {
        int err = errno;
        if (replace) rename(bak, path);
        errno = err;
        return FONTCACHE_RENAME_ERROR;
    }
    remove(bak);
    return FONTCACHE_OK;
}

FontCacheData fontcache_load(const FontCacheIO *io, const char *dir,
                             const FontCacheOptions *opts, FontCacheReport *r) {
    FontCacheReport local;
    if (!r) r = &local;
    *r = (FontCacheReport){0};
    FontCacheData font = {0};
    unsigned flags = opts ? opts->flags : 0;
    const FontCacheSpec *spec = fontcache_spec(opts ? opts->language : FONTCACHE_ZH_HANS);
    if (!spec) { r->request = FONTCACHE_UNSUPPORTED; return font; }
    int only = (flags & FONTCACHE_CACHE_ONLY) != 0;
    int refresh = (flags & FONTCACHE_FORCE_REFRESH) != 0;
    if (flags & FONTCACHE_NO_CACHE) dir = NULL;
    if (!io || !io->alloc || !io->release || (only && (!dir || refresh)) ||
        (refresh && !dir) || (flags & ~(FONTCACHE_NO_LOG | FONTCACHE_NO_CACHE |
                                        FONTCACHE_CACHE_ONLY | FONTCACHE_FORCE_REFRESH))) {
        r->request = FONTCACHE_BAD_OPTIONS;
        return font;
    }
    r->request = FONTCACHE_OK;
    char path[256], tmp[264], bak[264];
    int replace = 0, write = dir != NULL;
    if (dir) {
        int len = snprintf(path, sizeof path, "%s/%s.3dfc", dir, spec->tag);
        if (!*dir || len < 0 || (size_t)len >= sizeof path) {
            r->request = FONTCACHE_BAD_OPTIONS;
            return font;
        }
        snprintf(tmp, sizeof tmp, "%s.tmp", path);
        snprintf(bak, sizeof bak, "%s.bak", path);
        FILE *f = fopen(path, "rb");
        replace = f != NULL;
        if (!f && errno == ENOENT) {
            f = fopen(bak, "rb");
            r->recovered = f != NULL;
        }
        if (!f) {
            r->cache_errno = errno;
            r->cache = errno == ENOENT ? FONTCACHE_MISSING : FONTCACHE_OPEN_ERROR;
            if (r->cache == FONTCACHE_OPEN_ERROR) write = 0;
        } else {
            uint8_t h[FONTCACHE_HEADER_SIZE];
            r->cache = header(f, spec->title_id, h);
            if (r->cache == FONTCACHE_OK) {
                if (refresh) r->cache = FONTCACHE_SKIP;
                else font = cached(io, f, h, r);
            }
            if (ferror(f)) { write = 0; r->cache_errno = errno; }
            fclose(f);
            if (font.data) {
                if (r->recovered && !only && rename(bak, path)) {
                    r->save = FONTCACHE_RENAME_ERROR;
                    r->save_errno = errno;
                }
                r->source = font.source;
                return font;
            }
            if (r->cache == FONTCACHE_ALLOC_ERROR) return font;
            if (r->cache == FONTCACHE_NEWER_FORMAT || r->cache == FONTCACHE_UNSUPPORTED) write = 0;
        }
    }
    if (only || !io->open_source) return font;
    errno = 0;
    FILE *in = io->open_source(io->context, spec);
    if (!in) {
        r->title = FONTCACHE_OPEN_ERROR;
        r->title_errno = errno;
        return font;
    }
    font = fc_read_source(io, in, r);
    if (ferror(in)) r->title_errno = errno;
    fclose(in);
    r->source = font.source;
    if (font.data && write) {
        errno = 0;
        r->save = store(path, tmp, bak, replace, spec->title_id, font);
        if (r->save != FONTCACHE_OK) {
            r->save_errno = errno;
            remove(tmp);
        }
    }
    return font;
}
