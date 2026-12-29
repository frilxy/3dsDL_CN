// SPDX-License-Identifier: MIT
#ifndef CNFONT_3DS_H
#define CNFONT_3DS_H
#include "cnfont.h"
#include <3ds/font.h>
#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    CFNT_s *font;
    CnFontSource source;
} CnFont3DS;

// Call on the main thread after FS initialization. If neither source is
// available, returns the borrowed system font, or NULL if mapping also fails.
CnFont3DS cnfont_open(void);
void cnfont_close(CnFont3DS *handle);

// For consumers like Citro2D that relocate their own copy. free(result.data)
// after importing it. No system fallback: shared pointers are NOT file bytes.
CnFont cnfont_read_raw(void);

#ifdef __cplusplus
}
#endif
#endif
