// SPDX-License-Identifier: MIT
#ifndef FONTCACHE_INTERNAL_H
#define FONTCACHE_INTERNAL_H
#include "fontcache.h"
#include <stdlib.h>
#define FC_LIMIT (4u * 1024u * 1024u)

// Scratch space lives only during LZ11 input OR staging verification, never
// both. Don't touch the caller's font allocator (often the GPU linear pool).
#ifndef FONTCACHE_IO_SIZE
#define FONTCACHE_IO_SIZE 32768u
#endif
typedef struct {
    uint8_t *data;
    size_t capacity;
    uint8_t small[512];
} FcScratch;

static inline void fc_scratch_init(FcScratch *s) {
    s->data = FONTCACHE_IO_SIZE ? malloc(FONTCACHE_IO_SIZE) : NULL;
    s->capacity = s->data ? FONTCACHE_IO_SIZE : sizeof s->small;
    if (!s->data) s->data = s->small;
}
static inline void fc_scratch_free(FcScratch *s) {
    if (s->data != s->small) free(s->data);
}
int fc_valid(const uint8_t *p, uint32_t size);
FontCacheData fc_read_source(const FontCacheIO *io, FILE *in, FontCacheReport *r);
#endif
