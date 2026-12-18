#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "lrc_dx_req_id.h"
#include "lrc_dx_sec_hdr.h"
#include "lrc_dx_json_builder.h"
#include "lrc_dx_dispatch.h"

static int route_health(LrcDxCtx *ctx, void *ud) {
    (void)ud;
    char body[160];
    LrcDxJsonBuf jb;
    lrc_dx_jb_init(&jb, body, sizeof(body));
    lrc_dx_jb_obj_start(&jb);
    lrc_dx_jb_kv_str(&jb, "status", "ok");
    lrc_dx_jb_kv_long(&jb, "uptime", 42);
    lrc_dx_jb_kv_bool(&jb, "ready", 1);
    lrc_dx_jb_obj_end(&jb);
    assert(jb.overflow == 0);
    return lrc_dx_ctx_json_ok(ctx, 200, "payload", body);
}

int main(void) {
    LrcRequest req;
    memset(&req, 0, sizeof(req));
    req.header_count = 1;
    snprintf(req.headers[0].key, sizeof(req.headers[0].key), "X-Request-Id");
    snprintf(req.headers[0].val, sizeof(req.headers[0].val), "trace-99");

    LrcResponse res;
    LrcDxCtx ctx;
    lrc_dx_ctx_init(&ctx, &req, &res, NULL);

    LrcDxReqIdGen gen;
    lrc_dx_req_id_gen_init(&gen, 10);
    assert(lrc_dx_req_id_attach(&gen, &ctx) == 0);
    assert(strstr(res.extra_headers, "X-Request-Id: trace-99\r\n") != NULL);

    LrcDxSecPolicy pol = lrc_dx_sec_policy_default();
    pol.no_cache_api = 1;
    assert(lrc_dx_sec_apply(&pol, &ctx) == 0);
    assert(strstr(res.extra_headers, "X-Content-Type-Options: nosniff\r\n") != NULL);
    assert(strstr(res.extra_headers, "Cache-Control: no-store\r\n") != NULL);

    LrcDxDispatcher disp;
    lrc_dx_dispatch_init(&disp);
    assert(lrc_dx_dispatch_on(&disp, "GET", "/health", route_health, NULL) == 0);
    assert(lrc_dx_dispatch_exec(&disp, &ctx, "GET", "/health") == 200 || res.status == 200);
    assert(lrc_dx_dispatch_exec(&disp, &ctx, "POST", "/health") == 405 || res.status == 405);
    assert(lrc_dx_dispatch_exec(&disp, &ctx, "GET", "/missing") == 404 || res.status == 404);

    printf("[OK] test_lrc_dx_pack4 passed (hits=%lu 405=%lu 404=%lu)\n",
           disp.routes[0].hits, disp.method_not_allowed, disp.not_found);
    return 0;
}
