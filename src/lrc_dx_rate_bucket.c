#include "lrc_dx_rate_bucket.h"
#include <stdio.h>
#include <string.h>

static size_t bucket_hash(const char *s) {
    size_t h = 1469598103934665603ULL;
    for (const unsigned char *p = (const unsigned char *)s; *p; ++p) {
        h ^= *p;
        h *= 1099511628211ULL;
    }
    return h;
}

void lrc_dx_bucket_init(LrcDxRateBucket *b, unsigned int limit, unsigned long window_ticks) {
    if (!b) return;
    memset(b, 0, sizeof(*b));
    b->limit = limit == 0 ? 1 : limit;
    b->window_ticks = window_ticks == 0 ? 1 : window_ticks;
}

int lrc_dx_bucket_allow(LrcDxRateBucket *b, const char *key, unsigned long now_tick) {
    if (!b || !key || key[0] == '\0') return 0;
    unsigned long win = now_tick / b->window_ticks;
    size_t start = bucket_hash(key) % LRC_DX_BUCKET_SLOTS;
    size_t victim = start;

    for (size_t i = 0; i < LRC_DX_BUCKET_SLOTS; ++i) {
        size_t idx = (start + i) % LRC_DX_BUCKET_SLOTS;
        LrcDxBucketSlot *s = &b->slots[idx];
        if (!s->used || strcmp(s->key, key) == 0) {
            victim = idx;
            break;
        }
        if (s->window_id < win) {
            victim = idx;
            break;
        }
    }

    LrcDxBucketSlot *slot = &b->slots[victim];
    if (!slot->used || strcmp(slot->key, key) != 0 || slot->window_id != win) {
        slot->used = 1;
        slot->window_id = win;
        slot->count = 0;
        snprintf(slot->key, sizeof(slot->key), "%s", key);
    }

    if (slot->count >= b->limit) {
        b->blocked += 1;
        return 0;
    }
    slot->count += 1;
    b->allowed += 1;
    return 1;
}
