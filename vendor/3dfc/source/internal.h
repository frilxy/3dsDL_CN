// SPDX-License-Identifier: MIT
#ifndef FONTCACHE_INTERNAL_H
#define FONTCACHE_INTERNAL_H
#include "fontcache.h"
#define FC_LIMIT (4u * 1024u * 1024u)
int fc_valid(const uint8_t *p, uint32_t size);
FontCacheData fc_read_source(const FontCacheIO *io, FILE *in, FontCacheReport *r);
#endif
