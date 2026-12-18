#include "lrc_dx_cache.h"
#include <stdio.h>
#include <string.h>

static size_t cache_hash(const char *s) {
    size_t h = 1469598103934665603ULL;
    for (const unsigned char *p = (const unsigned char *)s; *p; ++p) {
        h ^= *p;
        h *= 1099511628211ULL;
    }
    return h;
}

void lrc_dx_cache_init(LrcDxCache *cache) {
    if (!cache) return;
    memset(cache, 0, sizeof(*cache));
}

int lrc_dx_cache_put(LrcDxCache *cache, const char *key, const char *val,
                     unsigned long now_tick, unsigned long ttl_ticks) {
    if (!cache || !key || !val || key[0] == '\0') return -1;
    size_t start = cache_hash(key) % LRC_DX_CACHE_SLOTS;
    size_t victim = start;
    unsigned long oldest_exp = (unsigned long)-1;

    for (size_t i = 0; i < LRC_DX_CACHE_SLOTS; ++i) {
        size_t idx = (start + i) % LRC_DX_CACHE_SLOTS;
        LrcDxCacheSlot *s = &cache->slots[idx];
        if (!s->used || strcmp(s->key, key) == 0 || s->expire_tick <= now_tick) {
            victim = idx;
            break;
        }
        if (s->expire_tick < oldest_exp) {
            oldest_exp = s->expire_tick;
            victim = idx;
        }
    }

    LrcDxCacheSlot *dst = &cache->slots[victim];
    if (dst->used && strcmp(dst->key, key) != 0 && dst->expire_tick > now_tick) {
        cache->evictions += 1;
    }
    dst->used = 1;
    dst->expire_tick = now_tick + (ttl_ticks == 0 ? 1 : ttl_ticks);
    snprintf(dst->key, sizeof(dst->key), "%s", key);
    snprintf(dst->val, sizeof(dst->val), "%s", val);
    return 0;
}

int lrc_dx_cache_get(LrcDxCache *cache, const char *key, unsigned long now_tick,
                     char *out, size_t out_cap) {
    if (!cache || !key || !out || out_cap == 0) return 0;
    size_t start = cache_hash(key) % LRC_DX_CACHE_SLOTS;
    for (size_t i = 0; i < LRC_DX_CACHE_SLOTS; ++i) {
        size_t idx = (start + i) % LRC_DX_CACHE_SLOTS;
        LrcDxCacheSlot *s = &cache->slots[idx];
        if (!s->used) continue;
        if (strcmp(s->key, key) == 0) {
            if (s->expire_tick <= now_tick) {
                s->used = 0;
                cache->misses += 1;
                return 0;
            }
            snprintf(out, out_cap, "%s", s->val);
            cache->hits += 1;
            return 1;
        }
    }
    cache->misses += 1;
    return 0;
}

void lrc_dx_cache_invalidate(LrcDxCache *cache, const char *key) {
    if (!cache || !key) return;
    for (size_t i = 0; i < LRC_DX_CACHE_SLOTS; ++i) {
        if (cache->slots[i].used && strcmp(cache->slots[i].key, key) == 0) {
            cache->slots[i].used = 0;
        }
    }
}
