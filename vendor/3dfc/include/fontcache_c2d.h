// SPDX-License-Identifier: MIT
#pragma once
#include <citro2d.h>
#include "fontcache.h"

#ifdef __cplusplus
extern "C" {
#endif

// Optional single-buffer adapter. Only for the audited Citro2D ABI.
// NULL means no custom font. Fall back with C2D_TextParse if appropriate.
C2D_Font fontcache_c2d_load(const FontCacheOptions *options, FontCacheReport *report);
// Call after the last GPU frame. Do NOT pass this handle to C2D_FontFree.
void fontcache_c2d_free(C2D_Font font);

#ifdef __cplusplus
}
#endif
