// SPDX-License-Identifier: Zlib
// Adapted from devkitPro/citro2d v1.7.0 source/internal.h and source/font.c
// (147b02aae021da61b1f620446ad2892ecc45411e). See LICENSE.citro2d.
// Modified: wrap an already relocated font, own its linear allocation, and
// keep the descriptor array inline with our handle. No upstream symbols replaced.
#include "fontloader_c2d.h"
#include "../../source/bridge.h"
#include <stdlib.h>

#if !defined(FONTLOADER_C2D_ABI) || (FONTLOADER_C2D_ABI != 10700 && FONTLOADER_C2D_ABI != 10600)
#error "Only audited Citro2D 1.6.0 (10600) and 1.7.0 (10700) are supported"
#endif

// The public header only forward declares this type. Keep this compatibility
// boundary out of source/ so ordinary libctru builds never depend on its layout.
struct C2D_Font_s {
    CFNT_s *cfnt;
    C3D_Tex *glyphSheets;
    float textScale;
};

typedef struct {
    struct C2D_Font_s handle;
    C3D_Tex sheets[];
} BoundFont;

static FontLoaderStatus bind_font(CFNT_s *cfnt, void *context) {
    const TGLP_s *g = cfnt->finf.tglp;
    BoundFont *owned = calloc(1, sizeof *owned + g->nSheets * sizeof(C3D_Tex));
    if (!owned) return FONTLOADER_ALLOC_ERROR;
    owned->handle.cfnt = cfnt;
    owned->handle.glyphSheets = owned->sheets;
    owned->handle.textScale = 30.0f / g->cellHeight;
    for (unsigned i = 0; i < g->nSheets; ++i) {
        C3D_Tex *t = &owned->sheets[i];
        t->data = g->sheetData + i * g->sheetSize;
        t->size = g->sheetSize;
        t->fmt = g->sheetFmt;
        t->width = g->sheetWidth;
        t->height = g->sheetHeight;
        C3D_TexSetFilter(t, GPU_LINEAR, GPU_LINEAR);
        C3D_TexSetWrap(t, GPU_CLAMP_TO_BORDER, GPU_CLAMP_TO_BORDER);
    }
    *(C2D_Font *)context = &owned->handle;
    return FONTLOADER_OK;
}

C2D_Font fontloader_c2d_load(const FontLoaderOptions *o, FontLoaderReport *r) {
    C2D_Font result = NULL;
    fl_bind_linear(o, r, bind_font, &result);
    return result;
}

void fontloader_c2d_free(C2D_Font font) {
    if (!font) return;
    linearFree(font->cfnt);
    free((BoundFont *)font);
}
