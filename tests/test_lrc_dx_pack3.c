#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "lrc_dx_form_val.h"
#include "lrc_dx_rate_bucket.h"
#include "lrc_dx_res_meta.h"

int main(void) {
    LrcRequest req;
    memset(&req, 0, sizeof(req));
    req.header_count = 1;
    snprintf(req.headers[0].key, sizeof(req.headers[0].key), "If-None-Match");
    snprintf(req.headers[0].val, sizeof(req.headers[0].val), "\"lrc-deadbeef\"");

    LrcResponse res;
    LrcDxCtx ctx;
    lrc_dx_ctx_init(&ctx, &req, &res, NULL);

    LrcDxValReport rep;
    lrc_dx_val_init(&rep);
    assert(lrc_dx_val_slug(&rep, "slug", "order_42-ok", 32) == 1);
    assert(lrc_dx_val_int_range(&rep, "qty", 5, 1, 100) == 1);
    assert(lrc_dx_val_is_ok(&rep) == 1);

    assert(lrc_dx_val_slug(&rep, "slug", "bad slug!", 32) == 0);
    assert(lrc_dx_val_respond_if_err(&rep, &ctx) == 422 || res.status == 422);
    assert(strstr(res.body, "slug:bad_slug") != NULL);

    LrcDxRateBucket b;
    lrc_dx_bucket_init(&b, 2, 10);
    assert(lrc_dx_bucket_allow(&b, "client_a", 1) == 1);
    assert(lrc_dx_bucket_allow(&b, "client_a", 2) == 1);
    assert(lrc_dx_bucket_allow(&b, "client_a", 3) == 0);
    assert(lrc_dx_bucket_allow(&b, "client_a", 12) == 1);

    lrc_dx_ctx_init(&ctx, &req, &res, NULL);
    const char *payload = "{\"ok\":true}";
    assert(lrc_dx_res_set_cache_control(&ctx, "public, max-age=60") == 0);
    assert(lrc_dx_res_set_etag_bytes(&ctx, payload, strlen(payload)) == 0);
    assert(strstr(res.extra_headers, "Cache-Control: public, max-age=60\r\n") != NULL);
    assert(strstr(res.extra_headers, "ETag: \"lrc-") != NULL);
    assert(lrc_dx_res_etag_matches(&ctx, "\"lrc-deadbeef\"") == 1);

    printf("[OK] test_lrc_dx_pack3 passed (allowed=%lu blocked=%lu)\n", b.allowed, b.blocked);
    return 0;
}
