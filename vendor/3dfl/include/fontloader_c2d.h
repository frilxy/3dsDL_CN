// SPDX-License-Identifier: MIT
#pragma once
#include <citro2d.h>
#include "fontloader.h"
#ifdef __cplusplus
extern "C" {
#endif
// NULL means no custom font. Use the default text API for fallback.
C2D_Font fontloader_c2d_load(const FontLoaderOptions *options, FontLoaderReport *report);
// Call once after the GPU is done. Never use C2D_FontFree on this handle.
void fontloader_c2d_free(C2D_Font font);
#ifdef __cplusplus
}
#endif
