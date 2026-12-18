#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "lrc_dx.h"

static int mw_reject_ctx = 0;
static int mw_calls = 0;
static int handler_calls = 0;

static int mw_guard(const LrcRequest *req, LrcResponse *res, LrcArena *arena, void *ctx) {
    (void)req; (void)res; (void)arena; (void)ctx;
    mw_calls++;
    return mw_reject_ctx ? 401 : 0;
}

static void ok_handler(const LrcRequest *req, LrcResponse *res, LrcArena *arena, void *ctx) {
    (void)req; (void)res; (void)arena; (void)ctx;
    handler_calls++;
}

int main(void) {
    /* 1) Buffer append + overflow marking */
    char raw[12];
    LrcDxBuf b;
    lrc_dx_buf_init(&b, raw, sizeof(raw));
    assert(lrc_dx_buf_append_cstr(&b, "hello") == 0);
    assert(b.overflow == 0);
    assert(lrc_dx_buf_append_cstr(&b, " world!") != 0);
    assert(b.overflow == 1);
    assert(strlen(b.data) < sizeof(raw));

    /* 2) JSON escaping */
    char jbuf[128];
    LrcDxBuf jb;
    lrc_dx_buf_init(&jb, jbuf, sizeof(jbuf));
    assert(lrc_dx_buf_append_json_str(&jb, "a\"b\nc\td") == 0);
    assert(strcmp(jb.data, "\"a\\\"b\\nc\\td\"") == 0);

    /* 3) Query parsing + int validation */
    char qv[64];
    assert(lrc_dx_query_get("page=3&name=ali+reza%21", "name", qv, sizeof(qv)) != NULL);
    assert(strcmp(qv, "ali reza!") == 0);

    int page = 0;
    assert(lrc_dx_query_int("page=3&bad=12x", "page", 1, &page) == 1 && page == 3);
    assert(lrc_dx_query_int("page=3&bad=12x", "bad", 1, &page) == -1 && page == 1);
    assert(lrc_dx_query_int("page=3", "missing", 7, &page) == 0 && page == 7);

    /* 4) Pipeline short-circuit */
    LrcRequest req;
    memset(&req, 0, sizeof(req));
    LrcResponse res;
    memset(&res, 0, sizeof(res));

    const LrcDxMwFn mws[] = { mw_guard };
    LrcDxPipeline pipe = { .mws = mws, .mw_count = 1, .handler = ok_handler, .ctx = NULL };

    mw_reject_ctx = 1;
    assert(lrc_dx_run_pipeline(&pipe, &req, &res, NULL) == 401);
    assert(mw_calls == 1 && handler_calls == 0);

    mw_reject_ctx = 0;
    assert(lrc_dx_run_pipeline(&pipe, &req, &res, NULL) == 0);
    assert(mw_calls == 2 && handler_calls == 1);

    printf("[OK] test_lrc_dx passed\n");
    return 0;
}
