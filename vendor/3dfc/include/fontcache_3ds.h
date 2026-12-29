// SPDX-License-Identifier: MIT
#ifndef FONTCACHE_3DS_H
#define FONTCACHE_3DS_H
#include "fontcache.h"
#include <3ds/font.h>
#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    CFNT_s *font;
    FontCacheSource source;
} FontCache3DS;

// Call once on the main thread after FS/APT initialization. Reuse the handle.
// Options and report may be NULL. Never relocate the returned font again.
FontCache3DS fontcache_open(void);
FontCache3DS fontcache_open_ex(const FontCacheOptions *options, FontCacheReport *report);
void fontcache_close(FontCache3DS *handle);

// Unrelocated CFNT for Citro2D. free(result.data) after import. No fallback.
FontCacheData fontcache_read_raw(void);
FontCacheData fontcache_read_raw_ex(const FontCacheOptions *options, FontCacheReport *report);
#ifdef __cplusplus
}
#endif
#endif
