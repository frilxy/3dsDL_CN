// SPDX-License-Identifier: MIT
#ifndef FONTLOADER_H
#define FONTLOADER_H
#include <stdint.h>
#include <stdio.h>
#ifdef __cplusplus
extern "C" {
#endif

#define FONTLOADER_VERSION "2.0.0"
#define FONTLOADER_DEFAULT_BUFFER (128u * 1024u)
#define FONTLOADER_MAX_BUFFER (256u * 1024u)

typedef enum {
    FONTLOADER_ZH_HANS = 0,
    FONTLOADER_ZH_HANT, FONTLOADER_KO, FONTLOADER_STD // reserved only
} FontLoaderLanguage;
typedef struct {
    const char *tag;
    uint64_t title_id;
    const char *filename;
} FontLoaderSpec;
typedef struct {
    FontLoaderLanguage language;
    uint32_t buffer_size; // bytes; 0 = 128 KiB; maximum 256 KiB
} FontLoaderOptions;
typedef enum { FONT_SOURCE_NONE, FONT_SOURCE_NAND, FONT_SOURCE_FALLBACK } FontLoaderSource;
typedef enum {
    FONTLOADER_OK, FONTLOADER_UNSUPPORTED, FONTLOADER_BAD_OPTIONS,
    FONTLOADER_MOUNT_ERROR, FONTLOADER_OPEN_ERROR, FONTLOADER_READ_ERROR,
    FONTLOADER_HEADER_ERROR, FONTLOADER_SIZE_ERROR, FONTLOADER_ALLOC_ERROR,
    FONTLOADER_LZ11_ERROR, FONTLOADER_CFNT_ERROR, FONTLOADER_BIND_ERROR
} FontLoaderStatus;
typedef struct {
    FontLoaderLanguage language;
    FontLoaderSource source;
    FontLoaderStatus status; // original NAND error even when fallback succeeds
    uint64_t title_id;
    uint32_t compressed_size, font_size, buffer_size, elapsed_ms;
    int32_t mount_result;
    int file_error, allocation_result; // errno, ENOMEM on allocation failure
} FontLoaderReport;
typedef struct {
    uint8_t *data;
    uint32_t size;
} FontLoaderData;

const FontLoaderSpec *fontloader_spec(FontLoaderLanguage language);
const char *fontloader_status_name(FontLoaderStatus status);
const char *fontloader_source_name(FontLoaderSource source);

// Portable decoder: caller provides an open NAND font stream at offset 0,
// closes it afterwards, and releases successful data with the same allocator.
// The decoder never opens a path or writes. Options and report are optional.
FontLoaderData fontloader_load(FILE *in, void *(*alloc)(size_t), void (*release)(void *),
                               const FontLoaderOptions *options, FontLoaderReport *report);
#ifdef __cplusplus
}
#endif
#endif
