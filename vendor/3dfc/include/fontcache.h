// SPDX-License-Identifier: MIT
#ifndef FONTCACHE_H
#define FONTCACHE_H
#include <stdint.h>
#include <stdio.h>
#ifdef __cplusplus
extern "C" {
#endif

#define FONTCACHE_VERSION "1.1.0"
#define FONTCACHE_FORMAT 1u
#define FONTCACHE_HEADER_SIZE 32u
#define FONTCACHE_ROOT "sdmc:/3ds/3dfc"
#define FONTCACHE_CACHE_DIR FONTCACHE_ROOT "/cache"
#define FONTCACHE_LOG_DIR FONTCACHE_ROOT "/logs"

// Only registered languages may be used. Zero initialization selects zh-Hans.
typedef enum {
    FONTCACHE_ZH_HANS = 0,
    FONTCACHE_ZH_HANT, FONTCACHE_KO, FONTCACHE_STD // reserved, not supported
} FontCacheLanguage;

typedef struct {
    const char *tag;
    uint64_t title_id;
    const char *filename;
} FontCacheSpec;

enum {
    FONTCACHE_NO_LOG = 1u << 0,
    FONTCACHE_NO_CACHE = 1u << 1,
    FONTCACHE_FORCE_REFRESH = 1u << 2,
    FONTCACHE_CACHE_ONLY = 1u << 3
};
typedef struct {
    const char *app_id; // 1-32 ASCII letters, digits, '-' or '_'; NULL = auto
    unsigned flags;
    FontCacheLanguage language;
} FontCacheOptions;

typedef enum {
    FONTCACHE_NONE, FONTCACHE_CACHE, FONTCACHE_TITLE, FONTCACHE_SYSTEM
} FontCacheSource;

typedef enum {
    FONTCACHE_SKIP, FONTCACHE_OK, FONTCACHE_MISSING, FONTCACHE_OPEN_ERROR,
    FONTCACHE_HEADER_ERROR, FONTCACHE_SIZE_ERROR, FONTCACHE_ALLOC_ERROR,
    FONTCACHE_READ_ERROR, FONTCACHE_LZ11_ERROR, FONTCACHE_CFNT_ERROR,
    FONTCACHE_CRC_ERROR, FONTCACHE_WRITE_ERROR, FONTCACHE_WRONG_TITLE,
    FONTCACHE_NEWER_FORMAT, FONTCACHE_UNSUPPORTED, FONTCACHE_BAD_OPTIONS,
    FONTCACHE_MOUNT_ERROR, FONTCACHE_RENAME_ERROR
} FontCacheStatus;

typedef struct {
    FontCacheStatus request, cache, title, save, log;
    FontCacheSource source;
    uint32_t requested, elapsed_ms;
    int32_t mount_result;
    int cache_errno, title_errno, save_errno, log_errno;
    int recovered; // loaded from backup after interrupted replacement
} FontCacheReport;

typedef struct {
    uint8_t *data;
    uint32_t size;
    FontCacheSource source;
} FontCacheData;

typedef struct {
    void *(*alloc)(size_t);
    void (*release)(void *);
    // Called on miss. The library closes the returned binary stream.
    FILE *(*open_source)(void *context, const FontCacheSpec *spec);
    void *context;
} FontCacheIO;

const FontCacheSpec *fontcache_spec(FontCacheLanguage language);
const char *fontcache_status_name(FontCacheStatus status);
const char *fontcache_source_name(FontCacheSource source);
uint32_t fontcache_crc32(const void *data, size_t size);

// Portable API: caller supplies an existing directory (NULL = no cache).
// Options and report may be NULL. No automatic log on this layer.
// Free non-NULL data exactly once with io->release. Serialize all calls.
FontCacheData fontcache_load(const FontCacheIO *io, const char *cache_dir,
                             const FontCacheOptions *options, FontCacheReport *report);
#ifdef __cplusplus
}
#endif
#endif
