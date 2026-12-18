#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "lrc_dx_validate.h"
#include "lrc_dx_json.h"

int main(void) {
    LrcRequest req;
    memset(&req, 0, sizeof(req));
    snprintf(req.query_raw, sizeof(req.query_raw), "page=99&per_page=0");
    req.header_count = 2;
    snprintf(req.headers[0].key, sizeof(req.headers[0].key), "Authorization");
    snprintf(req.headers[0].val, sizeof(req.headers[0].val), "Bearer tok_123");
    snprintf(req.headers[1].key, sizeof(req.headers[1].key), "Content-Type");
    snprintf(req.headers[1].val, sizeof(req.headers[1].val), "application/json");
    req.body = "{\"name\":\"ali\"}";
    req.body_len = strlen(req.body);

    LrcResponse res;
    LrcDxCtx ctx;
    lrc_dx_ctx_init(&ctx, &req, &res, NULL);

    const char *tok = NULL;
    assert(lrc_dx_require_bearer(&ctx, &tok) == 0 && strcmp(tok, "tok_123") == 0);
    assert(lrc_dx_require_json_body(&ctx, 1024) == 0);
    assert(lrc_dx_require_json_body(&ctx, 4) == -2);

    int page = 1, per_page = 15;
    lrc_dx_query_range_int(&ctx, "page", 1, 20, 1, &page);
    lrc_dx_query_range_int(&ctx, "per_page", 5, 100, 15, &per_page);
    assert(page == 20 && per_page == 5);

    assert(lrc_dx_ctx_json_meta_item(&ctx, 200, "user", "ali", page, per_page) == 0);
    assert(res.body_len == strlen(res.body));
    assert(strstr(res.body, "\"meta\":{\"page\":20,\"per_page\":5}") != NULL);

    const char *roles[2] = {"admin", "editor"};
    assert(lrc_dx_ctx_json_array_str(&ctx, 200, "roles", roles, 2) == 0);
    assert(strstr(res.body, "\"roles\":[\"admin\",\"editor\"]") != NULL);

    printf("[OK] test_lrc_dx_ext passed\n");
    return 0;
}
