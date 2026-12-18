#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "lrc_dx_ctx.h"

int main(void) {
    LrcRequest req;
    memset(&req, 0, sizeof(req));
    snprintf(req.query_raw, sizeof(req.query_raw), "page=4");
    req.header_count = 1;
    snprintf(req.headers[0].key, sizeof(req.headers[0].key), "X-Token");
    snprintf(req.headers[0].val, sizeof(req.headers[0].val), "secret");

    LrcResponse res;
    LrcDxCtx ctx;
    lrc_dx_ctx_init(&ctx, &req, &res, NULL);

    assert(strcmp(lrc_dx_ctx_header(&ctx, "x-token"), "secret") == 0);
    int page = 0;
    assert(lrc_dx_ctx_query_int(&ctx, "page", 1, &page) == 1 && page == 4);

    assert(lrc_dx_ctx_json_ok(&ctx, 200, "greeting", "hi \"team\"") == 0);
    assert(res.status == 200);
    assert(res.body_len == strlen(res.body));
    assert(strstr(res.body, "\"hi \\\"team\\\"\"") != NULL);

    assert(lrc_dx_ctx_json_err(&ctx, 401, "unauthorized", "bad token") == 401);
    assert(res.status == 401);
    assert(res.body_len == strlen(res.body));

    printf("[OK] test_lrc_dx_ctx passed\n");
    return 0;
}
