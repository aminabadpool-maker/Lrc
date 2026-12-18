#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "lrc_dx_filter.h"
#include "lrc_dx_pipeline.h"
#include "lrc_dx_cache.h"

static int stage_auth(LrcDxCtx *ctx, void *ud) {
    (void)ud;
    const char *h = lrc_dx_ctx_header(ctx, "Authorization");
    if (!h || strcmp(h, "Bearer ok") != 0) {
        return lrc_dx_ctx_json_err(ctx, 401, "unauthorized", "bad token");
    }
    return 0;
}

static int stage_ok(LrcDxCtx *ctx, void *ud) {
    (void)ud;
    return lrc_dx_ctx_json_ok(ctx, 200, "status", "ready");
}

int main(void) {
    LrcDemoStore store;
    lrc_demo_store_init(&store, 100);

    LrcRequest req;
    memset(&req, 0, sizeof(req));
    req.header_count = 1;
    snprintf(req.headers[0].key, sizeof(req.headers[0].key), "Authorization");
    snprintf(req.headers[0].val, sizeof(req.headers[0].val), "Bearer ok");

    LrcResponse res;
    LrcDxCtx ctx;
    lrc_dx_ctx_init(&ctx, &req, &res, NULL);

    assert(lrc_demo_store_create(&store, &ctx, "Beta") == 201 || res.status == 201);
    assert(lrc_demo_store_create(&store, &ctx, "Alpha") == 201 || res.status == 201);

    LrcDxFilterSpec spec = { .contains = "", .active_only = 1, .sort = LRC_SORT_TITLE_ASC, .page = 1, .per_page = 10 };
    int ids[8];
    size_t n = 0;
    LrcDxPageMeta meta;
    assert(lrc_demo_filter_query(&store, &spec, ids, 8, &n, &meta) == LRC_DX_OK);
    assert(n == 2 && ids[0] == 2 && ids[1] == 1);

    LrcDxAuditLog audit;
    lrc_dx_audit_init(&audit);
    LrcDxChain pipe;
    lrc_dx_chain_init(&pipe);
    assert(lrc_dx_chain_add(&pipe, "auth", stage_auth, NULL) == 0);
    assert(lrc_dx_chain_add(&pipe, "ok", stage_ok, NULL) == 0);

    lrc_dx_ctx_init(&ctx, &req, &res, NULL);
    assert(lrc_dx_chain_run(&pipe, &ctx, "GET", "/v1/ping", &audit) == 0 && res.status == 200);

    LrcDxCache cache;
    lrc_dx_cache_init(&cache);
    char out[64];
    assert(lrc_dx_cache_put(&cache, "k1", "v1", 10, 5) == 0);
    assert(lrc_dx_cache_get(&cache, "k1", 12, out, sizeof(out)) == 1 && strcmp(out, "v1") == 0);
    assert(lrc_dx_cache_get(&cache, "k1", 16, out, sizeof(out)) == 0);

    printf("[OK] test_lrc_dx_pack2 passed (hits=%lu misses=%lu)\n", cache.hits, cache.misses);
    return 0;
}
