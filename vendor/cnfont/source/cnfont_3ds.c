// SPDX-License-Identifier: MIT
#include "cnfont_3ds.h"
#include <stdlib.h>
#include <3ds/allocator/linear.h>
#include <3ds/romfs.h>
#include <3ds/result.h>

#define MOUNT_NAME "cnfont"

static FILE *open_title(void *context) {
    if (R_FAILED(romfsMountFromTitle(CNFONT_TITLE, MEDIATYPE_NAND, MOUNT_NAME))) return NULL;
    *(int *)context = 1;
    return fopen(MOUNT_NAME ":/" CNFONT_FILE, "rb");
}

static void *allocate(size_t n) { return linearMemAlign(n, 128); }

static CnFont read_title(void *(*alloc)(size_t), void (*release)(void *)) {
    int mounted = 0;
    const CnFontIO io = {alloc, release, open_title, &mounted};
    CnFont raw = cnfont_load(&io, CNFONT_CACHE);
    if (mounted) romfsUnmount(MOUNT_NAME);
    return raw;
}

CnFont cnfont_read_raw(void) { return read_title(malloc, free); }

CnFont3DS cnfont_open(void) {
    CnFont raw = read_title(allocate, linearFree);
    if (raw.data) {
        CFNT_s *font = (CFNT_s *)raw.data;
        fontFixPointers(font);
        font->signature = 0x554e4643u; // CFNU
        return (CnFont3DS){font, raw.source};
    }
    CFNT_s *fallback = fontGetSystemFont();
    return (CnFont3DS){fallback, fallback ? CNFONT_SYSTEM : CNFONT_NONE};
}

void cnfont_close(CnFont3DS *handle) {
    if (!handle) return;
    if (handle->font && handle->source != CNFONT_SYSTEM) linearFree(handle->font);
    *handle = (CnFont3DS){0};
}
