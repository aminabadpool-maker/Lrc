#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "lrc_dx_router.h"
#include "lrc_dx_query_ex.h"
#include "lrc_dx_audit.h"
#include "lrc_dx_crud_demo.h"

static int h_items_index(LrcDxCtx *ctx, int path_id, void *user_data) {
    (void)path_id;
    LrcDemoStore *store = (LrcDemoStore *)user_data;
    return lrc_demo_index(store, ctx);
}

static int h_items_show(LrcDxCtx *ctx, int path_id, void *user_data) {
    LrcDemoStore *store = (LrcDemoStore *)user_data;
    return lrc_demo_show(store, ctx, path_id);
}

int main(void) {
    LrcDemoStore store;
    lrc_demo_store_init(&store, 100000000);

    LrcDxRouter router;
    lrc_dx_router_init(&router);
    assert(lrc_dx_router_add(&router, "GET", "/api/items", h_items_index, &store) == 0);
    assert(lrc_dx_router_add(&router, "GET", "/api/items/{id}", h_items_show, &store) == 0);

    LrcDxAuditLog audit;
    lrc_dx_audit_init(&audit);

    LrcRequest req;
    memset(&req, 0, sizeof(req));
    req.header_count = 1;
    snprintf(req.headers[0].key, sizeof(req.headers[0].key), "Authorization");
    snprintf(req.headers[0].val, sizeof(req.headers[0].val), "Bearer bench_tok");
    snprintf(req.query_raw, sizeof(req.query_raw), "q=orders+api&page=2&per_page=10");

    char q_val[128];
    assert(lrc_dx_query_get_str(req.query_raw, "q", q_val, sizeof(q_val)) == 1);
    assert(strcmp(q_val, "orders api") == 0);

    LrcResponse res;
    LrcDxCtx ctx;
    lrc_dx_ctx_init(&ctx, &req, &res, NULL);
    assert(lrc_demo_store_create(&store, &ctx, "Invoice #1") == 201 || res.status == 201);

    const int iterations = 250000;
    struct timespec t0, t1;
    clock_gettime(CLOCK_MONOTONIC, &t0);

    for (int i = 0; i < iterations; ++i) {
        lrc_dx_ctx_init(&ctx, &req, &res, NULL);
        int rc = (i % 2 == 0)
            ? lrc_dx_router_dispatch(&router, &ctx, "GET", "/api/items")
            : lrc_dx_router_dispatch(&router, &ctx, "GET", "/api/items/1");
        assert(rc == 0 && res.status == 200);
        lrc_dx_audit_record(&audit, "GET", (i % 2 == 0) ? "/api/items" : "/api/items/1", res.status);
    }

    clock_gettime(CLOCK_MONOTONIC, &t1);
    double sec = (double)(t1.tv_sec - t0.tv_sec) + (double)(t1.tv_nsec - t0.tv_nsec) / 1e9;

    char metrics[512];
    size_t mlen = lrc_dx_audit_export_metrics(&audit, metrics, sizeof(metrics));
    assert(mlen > 0 && audit.total_requests == (unsigned long)iterations);
    assert(lrc_dx_router_dispatch(&router, &ctx, "DELETE", "/api/items") == 405);
    assert(lrc_dx_router_dispatch(&router, &ctx, "GET", "/api/missing") == 404);

    printf("[OK] test_lrc_dx_scale iters=%d elapsed=%.3fs ops_per_sec=%.0f\n",
           iterations, sec, sec > 0 ? (double)iterations / sec : 0.0);
    return 0;
}
