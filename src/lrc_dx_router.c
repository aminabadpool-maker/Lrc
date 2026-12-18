#include "lrc_dx_router.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int method_eq(const char *a, const char *b) {
    if (!a || !b) return 0;
    while (*a && *b) {
        if (toupper((unsigned char)*a) != toupper((unsigned char)*b)) return 0;
        ++a;
        ++b;
    }
    return *a == '\0' && *b == '\0';
}

static int match_pattern(const char *pattern, const char *path, int *out_id) {
    if (out_id) *out_id = -1;
    if (!pattern || !path) return 0;

    const char *p = pattern;
    const char *s = path;

    while (*p && *s) {
        if (strncmp(p, "{id}", 4) == 0) {
            const char *p_next = p + 4;
            const char *s_end = s;
            if (!isdigit((unsigned char)*s_end)) return 0;
            while (*s_end && isdigit((unsigned char)*s_end)) ++s_end;
            if (*p_next != '\0' && *s_end != *p_next) return 0;

            size_t nlen = (size_t)(s_end - s);
            if (nlen == 0 || nlen >= 16) return 0;
            char num[16];
            memcpy(num, s, nlen);
            num[nlen] = '\0';
            if (out_id) *out_id = atoi(num);
            p = p_next;
            s = s_end;
        } else {
            if (*p != *s) return 0;
            ++p;
            ++s;
        }
    }
    return (*p == '\0' && *s == '\0');
}

void lrc_dx_router_init(LrcDxRouter *router) {
    if (!router) return;
    memset(router, 0, sizeof(*router));
}

int lrc_dx_router_add(LrcDxRouter *router, const char *method, const char *pattern,
                      LrcDxRouteHandler handler, void *user_data) {
    if (!router || !method || !pattern || !handler) return -1;
    if (router->count >= LRC_DX_MAX_ROUTES) return -2;

    LrcDxRoute *r = &router->routes[router->count++];
    memset(r, 0, sizeof(*r));
    snprintf(r->method, sizeof(r->method), "%s", method);
    snprintf(r->pattern, sizeof(r->pattern), "%s", pattern);
    r->handler = handler;
    r->user_data = user_data;
    return 0;
}

int lrc_dx_router_dispatch(LrcDxRouter *router, LrcDxCtx *ctx, const char *method, const char *path) {
    if (!router || !ctx || !method || !path) return -1;

    int path_matched = 0;
    for (size_t i = 0; i < router->count; ++i) {
        int id = -1;
        if (match_pattern(router->routes[i].pattern, path, &id)) {
            path_matched = 1;
            if (method_eq(router->routes[i].method, method)) {
                router->routes[i].hits += 1;
                return router->routes[i].handler(ctx, id, router->routes[i].user_data);
            }
        }
    }

    if (path_matched) {
        router->method_not_allowed += 1;
        return lrc_dx_ctx_json_err(ctx, 405, "method_not_allowed", "HTTP method not allowed for route");
    }

    router->not_found += 1;
    return lrc_dx_ctx_json_err(ctx, 404, "route_not_found", "No matching route found");
}
