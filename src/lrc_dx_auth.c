#include "lrc_dx_auth.h"
#include "lrc_dx_validate.h"
#include <stdio.h>
#include <string.h>

static void append_www_auth(LrcResponse *res) {
    if (!res) return;
    const char *line = "WWW-Authenticate: Bearer realm=\"lrc\"\r\n";
    size_t cur = strlen(res->extra_headers);
    size_t cap = sizeof(res->extra_headers);
    size_t len = strlen(line);
    if (cur + len + 1 < cap) {
        memcpy(res->extra_headers + cur, line, len);
        res->extra_headers[cur + len] = '\0';
    }
}

int lrc_dx_auth_check_bearer_exact(LrcDxCtx *ctx, const char *expected_token) {
    if (!ctx || !expected_token || expected_token[0] == '\0') return -1;
    const char *tok = NULL;
    if (lrc_dx_require_bearer(ctx, &tok) != 0) {
        append_www_auth(ctx->res);
        return lrc_dx_ctx_json_err(ctx, 401, "unauthorized", "Bearer token required");
    }
    if (strcmp(tok, expected_token) != 0) {
        append_www_auth(ctx->res);
        return lrc_dx_ctx_json_err(ctx, 403, "forbidden", "Invalid token");
    }
    return 0;
}

int lrc_dx_auth_require_header_eq(LrcDxCtx *ctx, const char *header_name, const char *expected_val) {
    if (!ctx || !header_name || !expected_val) return -1;
    const char *got = lrc_dx_ctx_header(ctx, header_name);
    if (!got || strcmp(got, expected_val) != 0) {
        return lrc_dx_ctx_json_err(ctx, 403, "policy_denied", "Header policy mismatch");
    }
    return 0;
}
