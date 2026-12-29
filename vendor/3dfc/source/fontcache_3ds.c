// SPDX-License-Identifier: MIT
#include <3ds.h>
#include "bridge.h"
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#define MOUNT "fontcache"

typedef struct { Result result; int attempted; } Mount;

static FILE *open_title(void *context, const FontCacheSpec *spec) {
    Mount *mount = context;
    mount->attempted = 1;
    mount->result = romfsMountFromTitle(spec->title_id, MEDIATYPE_NAND, MOUNT);
    if (R_FAILED(mount->result)) return NULL;
    char path[96];
    snprintf(path, sizeof path, MOUNT ":/%s", spec->filename);
    return fopen(path, "rb");
}

static void *allocate(size_t n) { return linearMemAlign(n, 128); }

static int valid_id(const char *s) {
    if (!s || !*s) return 0;
    for (size_t i = 0; s[i]; ++i) {
        char c = s[i];
        if (i >= 32 || !((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                         (c >= '0' && c <= '9') || c == '-' || c == '_')) return 0;
    }
    return 1;
}

static void write_log(const FontCacheOptions *o, FontCacheReport *r, const char *api) {
    if (o->flags & FONTCACHE_NO_LOG) return;
    char automatic[17] = "default";
    const char *id = o->app_id;
    if (!valid_id(id)) {
        u64 program = 0;
        if (!envIsHomebrew() && R_SUCCEEDED(APT_GetProgramID(&program)) && program)
            snprintf(automatic, sizeof automatic, "%016llX", (unsigned long long)program);
        id = automatic;
    }
    const FontCacheSpec *spec = fontcache_spec(o->language);
    char path[128];
    snprintf(path, sizeof path, FONTCACHE_LOG_DIR "/%s.log", id);
    mkdir(FONTCACHE_LOG_DIR, 0777);
    FILE *out = fopen(path, "wb");
    if (!out) {
        r->log_errno = errno;
        r->log = FONTCACHE_OPEN_ERROR;
        return;
    }
    // One bounded record per project. No device identifiers or font data.
    int n = fprintf(out,
        "[3DFC]\nversion=%s\nformat=%u\napp=%s\napi=%s\nlanguage=%s\ntitle_id=%016llX\n"
        "[cache]\nread=%s\nerrno=%d\nbackup=%d\nsave=%s\nsave_errno=%d\n"
        "[title]\nread=%s\nmount_rc=0x%08lX\nerrno=%d\n"
        "[result]\nrequest=%s\nsource=%s\nrequested_bytes=%lu\nelapsed_ms=%lu\n",
        FONTCACHE_VERSION, FONTCACHE_FORMAT, id, api,
        spec ? spec->tag : "unsupported", (unsigned long long)(spec ? spec->title_id : 0),
        fontcache_status_name(r->cache), r->cache_errno, r->recovered,
        fontcache_status_name(r->save), r->save_errno, fontcache_status_name(r->title),
        (unsigned long)(uint32_t)r->mount_result, r->title_errno,
        fontcache_status_name(r->request), fontcache_source_name(r->source),
        (unsigned long)r->requested, (unsigned long)r->elapsed_ms);
    if (fclose(out) || n < 0) {
        r->log_errno = errno;
        r->log = FONTCACHE_WRITE_ERROR;
    } else r->log = FONTCACHE_OK;
}

static FontCacheData load(const FontCacheOptions *options, FontCacheReport *report,
                          CFNT_s **mapped, FcBind bind, void *context) {
    const FontCacheOptions defaults = {0};
    const FontCacheOptions *o = options ? options : &defaults;
    FontCacheReport local;
    FontCacheReport *r = report ? report : &local;
    const u64 start = osGetTime();
    Mount mount = {0};
    const FontCacheIO io = {mapped ? allocate : malloc, mapped ? linearFree : free,
                            open_title, &mount};
    int create = !(o->flags & (FONTCACHE_NO_CACHE | FONTCACHE_CACHE_ONLY));
    if (create || !(o->flags & FONTCACHE_NO_LOG)) {
        mkdir("sdmc:/3ds", 0777);
        mkdir(FONTCACHE_ROOT, 0777);
        if (create) mkdir(FONTCACHE_CACHE_DIR, 0777);
    }
    FontCacheData data = fontcache_load(&io, FONTCACHE_CACHE_DIR, o, r);
    if (mount.attempted) {
        r->mount_result = mount.result;
        if (R_SUCCEEDED(mount.result)) romfsUnmount(MOUNT);
        else { r->title = FONTCACHE_MOUNT_ERROR; r->title_errno = 0; }
    }
    if (mapped && data.data) {
        *mapped = (CFNT_s *)data.data;
        fontFixPointers(*mapped);
        (*mapped)->signature = 0x554e4643u; // CFNU
        if (bind) {
            r->request = bind(*mapped, context);
            if (r->request != FONTCACHE_OK) {
                linearFree(*mapped);
                *mapped = NULL;
                r->source = FONTCACHE_NONE;
            }
            data = (FontCacheData){0}; // transferred or released, never returned
        }
    } else if (mapped && !bind && r->request == FONTCACHE_OK && !(o->flags & FONTCACHE_CACHE_ONLY)) {
        *mapped = fontGetSystemFont();
        if (*mapped) r->source = FONTCACHE_SYSTEM;
    }
    r->elapsed_ms = (uint32_t)(osGetTime() - start);
    write_log(o, r, bind ? "citro2d" : mapped ? "libctru" : "raw");
    return data;
}

void fc_bind_linear(const FontCacheOptions *o, FontCacheReport *r, FcBind bind, void *context) {
    CFNT_s *mapped = NULL;
    load(o, r, &mapped, bind, context);
}

FontCacheData fontcache_read_raw_ex(const FontCacheOptions *o, FontCacheReport *r) {
    return load(o, r, NULL, NULL, NULL);
}
FontCacheData fontcache_read_raw(void) { return fontcache_read_raw_ex(NULL, NULL); }

FontCache3DS fontcache_open_ex(const FontCacheOptions *o, FontCacheReport *r) {
    FontCacheReport local;
    if (!r) r = &local;
    FontCache3DS result = {0};
    load(o, r, &result.font, NULL, NULL);
    result.source = r->source;
    return result;
}
FontCache3DS fontcache_open(void) { return fontcache_open_ex(NULL, NULL); }

void fontcache_close(FontCache3DS *handle) {
    if (!handle) return;
    if (handle->font && handle->source != FONTCACHE_SYSTEM) linearFree(handle->font);
    *handle = (FontCache3DS){0};
}
