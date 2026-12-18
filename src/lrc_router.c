#include "lrc.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
void lrc_init(LrcApp *app, uint16_t port) {
    memset(app, 0, sizeof(*app)); app->port = port; app->backlog = 256; app->arena_size = 32768;
    app->cap = 64; app->routes = calloc(app->cap, sizeof(LrcRoute));
}
void lrc_free(LrcApp *app) { if (!app) return; free(app->routes); app->routes = NULL; app->count = app->cap = 0; }
void lrc_use(LrcApp *app, LrcMiddleware mw) { if (app && mw && app->mw_count < LRC_MAX_MIDDLEWARES) app->middlewares[app->mw_count++] = mw; }
static void add_route(LrcApp *app, const char *m, const char *p, LrcHandler h) {
    if (!app || !p || !h) return;
    if (app->count == app->cap) { size_t nc = app->cap ? app->cap * 2 : 64; LrcRoute *nx = realloc(app->routes, nc * sizeof(LrcRoute)); if (!nx) return; app->routes = nx; app->cap = nc; }
    LrcRoute *r = &app->routes[app->count++]; snprintf(r->method, sizeof(r->method), "%s", m); snprintf(r->pattern, sizeof(r->pattern), "%s", p); r->handler = h;
}
void lrc_get(LrcApp *app, const char *p, LrcHandler h) { add_route(app, "GET", p, h); }
void lrc_post(LrcApp *app, const char *p, LrcHandler h) { add_route(app, "POST", p, h); }
void lrc_put(LrcApp *app, const char *p, LrcHandler h) { add_route(app, "PUT", p, h); }
void lrc_delete(LrcApp *app, const char *p, LrcHandler h) { add_route(app, "DELETE", p, h); }
int lrc_match_pattern(const char *pattern, const char *path, LrcKV *params, size_t *pcount) {
    const char *pp = pattern, *sp = path; size_t idx = 0;
    while (*pp && *sp) {
        if (*pp == '{') {
            const char *end = strchr(pp, '}'); if (!end) return 0;
            size_t klen = (size_t)(end - pp - 1); const char *se = strchr(sp, '/'); size_t vl = se ? (size_t)(se - sp) : strlen(sp);
            if (vl == 0) return 0;
            if (params) {
                if (idx >= LRC_MAX_PARAMS || klen >= sizeof(params[0].key) || vl >= sizeof(params[0].val)) return 0;
                memcpy(params[idx].key, pp + 1, klen); params[idx].key[klen] = '\0';
                lrc_url_decode(sp, vl, params[idx].val, sizeof(params[0].val)); idx++;
            }
            pp = end + 1; sp = se ? se : (sp + vl);
        } else { if (*pp != *sp) return 0; pp++; sp++; }
    }
    if (*pp == '\0' && *sp == '\0') { if (pcount) *pcount = idx; return 1; }
    return 0;
}
int lrc_dispatch(LrcApp *app, const LrcRequest *req, LrcResponse *res, LrcArena *arena) {
    app->total_requests++;
    LrcKV params_scratch[LRC_MAX_PARAMS];
    size_t param_count_scratch = 0;
    for (size_t i = 0; i < app->mw_count; i++) if (app->middlewares[i](req, res, arena) != 0) return res->status ? res->status : 403;
    int matched = 0;
    for (size_t i = 0; i < app->count; i++) {
        size_t pc = 0;
        if (lrc_match_pattern(app->routes[i].pattern, req->path, params_scratch, &pc)) {
            matched = 1; param_count_scratch = pc; (void)param_count_scratch;
            if (strcmp(app->routes[i].method, req->method) == 0) { res->status = 200; app->routes[i].handler(req, res, arena); app->ok_200++; return 200; }
        }
    }
    if (matched) { app->method_405++; lrc_json(res, 405, "{\"error\":\"method_not_allowed\"}"); return 405; }
    app->not_found_404++; lrc_json(res, 404, "{\"error\":\"not_found\"}"); return 404;
}
