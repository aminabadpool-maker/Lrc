#ifndef LRC_DX_CRUD_DEMO_H
#define LRC_DX_CRUD_DEMO_H

#include <stddef.h>
#include "lrc_dx_ctx.h"
#include "lrc_dx_middleware.h"

#define LRC_DEMO_SLOTS 64
#define LRC_DEMO_NAME_LEN 96

typedef struct {
    int id;
    int active;
    char title[LRC_DEMO_NAME_LEN];
} LrcDemoItem;

typedef struct {
    LrcDemoItem items[LRC_DEMO_SLOTS];
    int next_id;
    LrcDxRateLimiter rl;
} LrcDemoStore;

void lrc_demo_store_init(LrcDemoStore *store, int rate_limit);
int lrc_demo_index(LrcDemoStore *store, LrcDxCtx *ctx);
int lrc_demo_show(LrcDemoStore *store, LrcDxCtx *ctx, int id);
int lrc_demo_store_create(LrcDemoStore *store, LrcDxCtx *ctx, const char *title);
int lrc_demo_destroy(LrcDemoStore *store, LrcDxCtx *ctx, int id);

#endif
