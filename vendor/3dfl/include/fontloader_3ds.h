// SPDX-License-Identifier: MIT
#pragma once
#include "fontloader.h"
#include <3ds/font.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct {
    CFNT_s *font;
    FontLoaderSource source;
} FontLoader3DS;

// Always attempt the selected NAND title first. A shared fallback is borrowed.
FontLoader3DS fontloader_open(void);
FontLoader3DS fontloader_open_ex(const FontLoaderOptions *options, FontLoaderReport *report);
void fontloader_close(FontLoader3DS *handle);
// Unrelocated CFNT, or NULL data on failure; caller frees with free().
FontLoaderData fontloader_read_raw(void);
FontLoaderData fontloader_read_raw_ex(const FontLoaderOptions *options, FontLoaderReport *report);
#ifdef __cplusplus
}
#endif
