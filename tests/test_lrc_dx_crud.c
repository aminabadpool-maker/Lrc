#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "lrc_dx_crud_demo.h"

int main(void) {
    LrcDemoStore store;
    lrc_demo_store_init(&store, 100);

    LrcRequest req;
    memset(&req, 0, sizeof(req));
    req.header_count = 1;
    snprintf(req.headers[0].key, sizeof(req.headers[0].key), "Authorization");
    snprintf(req.headers[0].val, sizeof(req.headers[0].val), "Bearer dev_token");
    snprintf(req.query_raw, sizeof(req.query_raw), "page=1&per_page=10");

    LrcResponse res;
    LrcDxCtx ctx;
    lrc_dx_ctx_init(&ctx, &req, &res, NULL);

    assert(lrc_demo_store_create(&store, &ctx, "Orders API") == 201 || res.status == 201);
    assert(lrc_demo_show(&store, &ctx, 1) == 0 && res.status == 200);
    assert(lrc_demo_index(&store, &ctx) == 0 && res.status == 200);
    assert(lrc_demo_destroy(&store, &ctx, 1) == 0 && res.status == 200);
    assert(lrc_demo_show(&store, &ctx, 1) == 404 && res.status == 404);
    assert(strstr(res.extra_headers, "Access-Control-Allow-Origin:") != NULL);

    printf("[OK] test_lrc_dx_crud passed\n");
    return 0;
}
