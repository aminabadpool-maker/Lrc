#include "lrc_dx_dispatch.h"
#include "lrc_dx_status.h"
#include <stdio.h>
#include <string.h>

void lrc_dx_dispatch_init(LrcDxDispatcher *d) {
    if (!d) return;
    memset(d, 0, sizeof(*d));
}

int lrc_dx_dispatch_on(LrcDxDispatcher *d, const char *method, const char *path,
                       LrcDxRouteFn fn, void *ud) {
    if (!d || !method || !path || !fn || d->count >= LRC_DX_MAX_ROUTES) return -1;
    LrcDxRouteEntry *e = &d->routes[d->count++];
    snprintf(e->method, sizeof(e->method), "%s", method);
    snprintf(e->path, sizeof(e->path), "%s", path);
    e->handler = fn;
    e->user_data = ud;
    e->hits = 0;
    return 0;
}

int lrc_dx_dispatch_exec(LrcDxDispatcher *d, LrcDxCtx *ctx, const char *method, const char *path) {
    if (!d || !ctx || !method || !path) return -1;
    int path_seen = 0;
    for (size_t i = 0; i < d->count; ++i) {
        LrcDxRouteEntry *e = &d->routes[i];
        if (strcmp(e->path, path) == 0) {
            path_seen = 1;
            if (strcmp(e->method, method) == 0) {
                e->hits += 1;
                return e->handler(ctx, e->user_data);
            }
        }
    }
    if (path_seen) {
        d->method_not_allowed += 1;
        return lrc_dx_ctx_json_err(ctx, LRC_DX_ERR_METHOD, "method_not_allowed", "Method not allowed");
    }
    d->not_found += 1;
    return lrc_dx_ctx_json_err(ctx, LRC_DX_ERR_NOT_FOUND, "not_found", "Route not found");
}
