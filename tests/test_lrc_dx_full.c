#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "lrc_dx_json_obj.h"
#include "lrc_dx_auth.h"
#include "lrc_dx_crud_ext.h"

int main(void) {
    LrcDemoStore store;
    lrc_demo_store_init(&store, 100);

    LrcRequest req;
    memset(&req, 0, sizeof(req));
    req.header_count = 2;
    snprintf(req.headers[0].key, sizeof(req.headers[0].key), "Authorization");
    snprintf(req.headers[0].val, sizeof(req.headers[0].val), "Bearer secret_tok");
    snprintf(req.headers[1].key, sizeof(req.headers[1].key), "X-Env");
    snprintf(req.headers[1].val, sizeof(req.headers[1].val), "prod");

    LrcResponse res;
    LrcDxCtx ctx;
    lrc_dx_ctx_init(&ctx, &req, &res, NULL);

    assert(lrc_dx_auth_check_bearer_exact(&ctx, "secret_tok") == 0);
    assert(lrc_dx_auth_require_header_eq(&ctx, "X-Env", "prod") == 0);

    assert(lrc_demo_store_create(&store, &ctx, "Order #10") == 201 || res.status == 201);
    assert(lrc_demo_update_title(&store, &ctx, 1, "Order #10 Paid") == 0 && res.status == 200);
    assert(strstr(res.body, "\"title\":\"Order #10 Paid\"") != NULL);

    assert(lrc_demo_search_titles(&store, &ctx, "Paid") == 0 && res.status == 200);
    assert(strstr(res.body, "[\"Order #10 Paid\"]") != NULL);

    printf("[OK] test_lrc_dx_full passed\n");
    return 0;
}
