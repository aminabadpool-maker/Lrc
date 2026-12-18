#include "lrc_dx_validate.h"
#include <string.h>

int lrc_dx_require_bearer(const LrcDxCtx *ctx, const char **out_token) {
    if (!ctx || !ctx->req) return -1;
    const char *auth = lrc_dx_ctx_header(ctx, "Authorization");
    if (!auth) return -1;
    const char *prefix = "Bearer ";
    size_t plen = strlen(prefix);
    if (strncmp(auth, prefix, plen) != 0) return -1;
    const char *tok = auth + plen;
    if (*tok == '\0') return -1;
    if (out_token) *out_token = tok;
    return 0;
}

int lrc_dx_require_json_body(const LrcDxCtx *ctx, size_t max_bytes) {
    if (!ctx || !ctx->req) return -1;
    if (!lrc_dx_req_has_json_ct(ctx->req)) return -1;
    if (!ctx->req->body || ctx->req->body_len == 0) return -1;
    if (max_bytes > 0 && ctx->req->body_len > max_bytes) return -2;
    return 0;
}

int lrc_dx_query_range_int(const LrcDxCtx *ctx, const char *key, int min_v, int max_v, int fallback, int *out_v) {
    int v = fallback;
    int ok = lrc_dx_ctx_query_int(ctx, key, fallback, &v);
    if (v < min_v) v = min_v;
    if (v > max_v) v = max_v;
    if (out_v) *out_v = v;
    return ok;
}

int lrc_dx_str_non_empty_max(const char *s, size_t max_len) {
    if (!s || s[0] == '\0') return 0;
    size_t len = strlen(s);
    if (max_len > 0 && len > max_len) return 0;
    return 1;
}
