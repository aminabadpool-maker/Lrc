#ifndef LRC_DX_CACHE_H
#define LRC_DX_CACHE_H

#include <stddef.h>

#define LRC_DX_CACHE_SLOTS 128
#define LRC_DX_CACHE_KEY_LEN 64
#define LRC_DX_CACHE_VAL_LEN 192

typedef struct {
    int used;
    unsigned long expire_tick;
    char key[LRC_DX_CACHE_KEY_LEN];
    char val[LRC_DX_CACHE_VAL_LEN];
} LrcDxCacheSlot;

typedef struct {
    LrcDxCacheSlot slots[LRC_DX_CACHE_SLOTS];
    unsigned long hits;
    unsigned long misses;
    unsigned long evictions;
} LrcDxCache;

void lrc_dx_cache_init(LrcDxCache *cache);
int lrc_dx_cache_put(LrcDxCache *cache, const char *key, const char *val,
                     unsigned long now_tick, unsigned long ttl_ticks);
int lrc_dx_cache_get(LrcDxCache *cache, const char *key, unsigned long now_tick,
                     char *out, size_t out_cap);
void lrc_dx_cache_invalidate(LrcDxCache *cache, const char *key);

#endif
