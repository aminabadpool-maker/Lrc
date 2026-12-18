#include "lrc_dx_sec_hdr.h"
#include <string.h>

static int append_raw(LrcResponse *res, const char *s) {
    if (!res || !s) return -1;
    size_t cur = strlen(res->extra_headers);
    size_t cap = sizeof(res->extra_headers);
    size_t len = strlen(s);
    if (cur + len + 1 >= cap) return -1;
    memcpy(res->extra_headers + cur, s, len);
    res->extra_headers[cur + len] = '\0';
    return 0;
}

LrcDxSecPolicy lrc_dx_sec_policy_default(void) {
    LrcDxSecPolicy p = {
        .nosniff = 1,
        .deny_frame = 1,
        .strict_referrer = 1,
        .no_cache_api = 0
    };
    return p;
}

int lrc_dx_sec_apply(const LrcDxSecPolicy *pol, LrcDxCtx *ctx) {
    if (!pol || !ctx || !ctx->res) return -1;
    if (pol->nosniff && append_raw(ctx->res, "X-Content-Type-Options: nosniff\r\n") != 0) return -1;
    if (pol->deny_frame && append_raw(ctx->res, "X-Frame-Options: DENY\r\n") != 0) return -1;
    if (pol->strict_referrer && append_raw(ctx->res, "Referrer-Policy: strict-origin-when-cross-origin\r\n") != 0) return -1;
    if (pol->no_cache_api && append_raw(ctx->res, "Cache-Control: no-store\r\n") != 0) return -1;
    return 0;
}
