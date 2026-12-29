// SPDX-License-Identifier: MIT
#include <3ds.h>
#include "bridge.h"
#include <errno.h>
#include <stdlib.h>

#define MOUNT "fontloader"

static void *allocate(size_t n) { return linearMemAlign(n, 128); }

static FontLoaderData read_title(const FontLoaderOptions *o, FontLoaderReport *r, int linear) {
    FontLoaderData data = {0};
    *r = (FontLoaderReport){0};
    r->language = o ? o->language : FONTLOADER_ZH_HANS;
    const FontLoaderSpec *spec = fontloader_spec(r->language);
    if (!spec) { r->status = FONTLOADER_UNSUPPORTED; return data; }
    r->title_id = spec->title_id;
    if (o && o->buffer_size > FONTLOADER_MAX_BUFFER) {
        r->status = FONTLOADER_BAD_OPTIONS;
        return data;
    }
    Result result = romfsMountFromTitle(spec->title_id, MEDIATYPE_NAND, MOUNT);
    if (R_FAILED(result)) {
        r->mount_result = result;
        r->status = FONTLOADER_MOUNT_ERROR;
        return data;
    }
    char path[96];
    snprintf(path, sizeof path, MOUNT ":/%s", spec->filename);
    FILE *in = fopen(path, "rb");
    if (!in) {
        r->file_error = errno;
        r->status = FONTLOADER_OPEN_ERROR;
    } else {
        data = fontloader_load(in, linear ? allocate : malloc, linear ? linearFree : free, o, r);
        if (r->buffer_size && fseek(in, 0, SEEK_END) == 0) {
            long length = ftell(in);
            if (length > 0) r->compressed_size = (uint32_t)length;
        }
        fclose(in);
    }
    romfsUnmount(MOUNT);
    r->mount_result = result;
    return data;
}

FontLoaderData fontloader_read_raw_ex(const FontLoaderOptions *o, FontLoaderReport *r) {
    FontLoaderReport local;
    if (!r) r = &local;
    u64 start = osGetTime();
    FontLoaderData data = read_title(o, r, 0);
    r->elapsed_ms = (uint32_t)(osGetTime() - start);
    return data;
}

FontLoaderData fontloader_read_raw(void) { return fontloader_read_raw_ex(NULL, NULL); }

void fl_bind_linear(const FontLoaderOptions *o, FontLoaderReport *r, FlBind bind, void *context) {
    FontLoaderReport local;
    if (!r) r = &local;
    u64 start = osGetTime();
    FontLoaderData data = read_title(o, r, 1);
    if (data.data) {
        CFNT_s *font = (CFNT_s *)data.data;
        fontFixPointers(font);
        font->signature = 0x554e4643u; // CFNU, already relocated exactly once
        r->status = bind(font, context);
        if (r->status != FONTLOADER_OK) {
            linearFree(font);
            if (r->status == FONTLOADER_ALLOC_ERROR) r->allocation_result = ENOMEM;
            r->source = FONT_SOURCE_NONE;
        }
    }
    r->elapsed_ms = (uint32_t)(osGetTime() - start);
}

static FontLoaderStatus take(CFNT_s *font, void *out) {
    *(CFNT_s **)out = font;
    return FONTLOADER_OK;
}

FontLoader3DS fontloader_open_ex(const FontLoaderOptions *o, FontLoaderReport *r) {
    FontLoaderReport local;
    if (!r) r = &local;
    FontLoader3DS handle = {0};
    fl_bind_linear(o, r, take, &handle.font);
    if (!handle.font && r->status != FONTLOADER_UNSUPPORTED && r->status != FONTLOADER_BAD_OPTIONS) {
        handle.font = fontGetSystemFont(); // only after a failed NAND attempt
        if (handle.font) r->source = FONT_SOURCE_FALLBACK;
    }
    handle.source = r->source;
    return handle;
}

FontLoader3DS fontloader_open(void) { return fontloader_open_ex(NULL, NULL); }

void fontloader_close(FontLoader3DS *handle) {
    if (!handle) return;
    if (handle->source == FONT_SOURCE_NAND && handle->font) linearFree(handle->font);
    *handle = (FontLoader3DS){0};
}
