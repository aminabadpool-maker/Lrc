#ifndef LRC_DX_DISPATCH_H
#define LRC_DX_DISPATCH_H

#include <stddef.h>
#include "lrc_dx_ctx.h"

#define LRC_DX_MAX_ROUTES 32

typedef int (*LrcDxRouteFn)(LrcDxCtx *ctx, void *user_data);

typedef struct {
    char method[12];
    char path[96];
    LrcDxRouteFn handler;
    void *user_data;
    unsigned long hits;
} LrcDxRouteEntry;

typedef struct {
    LrcDxRouteEntry routes[LRC_DX_MAX_ROUTES];
    size_t count;
    unsigned long not_found;
    unsigned long method_not_allowed;
} LrcDxDispatcher;

void lrc_dx_dispatch_init(LrcDxDispatcher *d);
int lrc_dx_dispatch_on(LrcDxDispatcher *d, const char *method, const char *path,
                       LrcDxRouteFn fn, void *ud);
int lrc_dx_dispatch_exec(LrcDxDispatcher *d, LrcDxCtx *ctx, const char *method, const char *path);

#endif
