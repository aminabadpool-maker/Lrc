#ifndef LRC_DX_RATE_BUCKET_H
#define LRC_DX_RATE_BUCKET_H

#include <stddef.h>

#define LRC_DX_BUCKET_SLOTS 128
#define LRC_DX_BUCKET_KEY_LEN 48

typedef struct {
    int used;
    unsigned long window_id;
    unsigned int count;
    char key[LRC_DX_BUCKET_KEY_LEN];
} LrcDxBucketSlot;

typedef struct {
    LrcDxBucketSlot slots[LRC_DX_BUCKET_SLOTS];
    unsigned int limit;
    unsigned long window_ticks;
    unsigned long allowed;
    unsigned long blocked;
} LrcDxRateBucket;

void lrc_dx_bucket_init(LrcDxRateBucket *b, unsigned int limit, unsigned long window_ticks);
int lrc_dx_bucket_allow(LrcDxRateBucket *b, const char *key, unsigned long now_tick);

#endif
