#ifndef LRC_DX_ROUTER_H
#define LRC_DX_ROUTER_H

#include <stddef.h>
#include "lrc_dx_ctx.h"

#define LRC_DX_MAX_ROUTES 64
#define LRC_DX_ROUTE_PATTERN_LEN 128

typedef int (*LrcDxRouteHandler)(LrcDxCtx *ctx, int path_id, void *user_data);

typedef struct {
    char method[16];
    char pattern[LRC_DX_ROUTE_PATTERN_LEN];
    LrcDxRouteHandler handler;
    void *user_data;
    unsigned long hits;
} LrcDxRoute;

typedef struct {
    LrcDxRoute routes[LRC_DX_MAX_ROUTES];
    size_t count;
    unsigned long not_found;
    unsigned long method_not_allowed;
} LrcDxRouter;

void lrc_dx_router_init(LrcDxRouter *router);
int lrc_dx_router_add(LrcDxRouter *router, const char *method, const char *pattern,
                      LrcDxRouteHandler handler, void *user_data);
int lrc_dx_router_dispatch(LrcDxRouter *router, LrcDxCtx *ctx, const char *method, const char *path);

#endif
