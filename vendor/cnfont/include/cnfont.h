// SPDX-License-Identifier: MIT
#ifndef CNFONT_H
#define CNFONT_H
#include <stdint.h>
#include <stdio.h>
#ifdef __cplusplus
extern "C" {
#endif

#define CNFONT_CACHE "sdmc:/nsui-vc-zh-Hans-v1.bin"
#define CNFONT_TITLE UINT64_C(0x0004009B00014102)
#define CNFONT_FILE "cbf_zh-Hans-CN.bcfnt.lz"

typedef enum {
    CNFONT_NONE, CNFONT_HIT, CNFONT_CREATED, CNFONT_VOLATILE, CNFONT_SYSTEM
} CnFontSource;

typedef struct {
    uint8_t *data;
    uint32_t size;
    CnFontSource source;
} CnFont;

// Supply an allocator pair and a lazy source opener. The library closes the
// returned FILE. Unmount the source only after cnfont_load returns.
typedef struct {
    void *(*alloc)(size_t);
    void (*release)(void *);
    FILE *(*open_source)(void *context);
    void *context;
} CnFontIO;

// Returns owned, unrelocated CFNT bytes. Release once with io->release.
// cache_path == NULL disables SD access. Zero result on failure.
CnFont cnfont_load(const CnFontIO *io, const char *cache_path);

#ifdef __cplusplus
}
#endif
#endif
