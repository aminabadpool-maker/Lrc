#include "lrc_dx_ctx.h"
#include <string.h>

static void finalize_response(LrcResponse *res, int status, const char *ct, const char *body) {
    if (!res) return;
    char saved_extra[sizeof(res->extra_headers)];
    memcpy(saved_extra, res->extra_headers, sizeof(saved_extra));
    saved_extra[sizeof(saved_extra) - 1] = '\0';
    memset(res, 0, sizeof(*res));
    memcpy(res->extra_headers, saved_extra, sizeof(res->extra_headers));
    res->status = status;
    if (ct) {
        strncpy(res->content_type, ct, sizeof(res->content_type) - 1);
        res->content_type[sizeof(res->content_type) - 1] = '\0';
    }
    res->body = body ? body : "";
    res->body_len = strlen(res->body);
}

void lrc_dx_ctx_init(LrcDxCtx *ctx, const LrcRequest *req, LrcResponse *res, LrcArena *arena) {
    if (!ctx) return;
    memset(ctx, 0, sizeof(*ctx));
    ctx->req = req;
    ctx->res = res;
    ctx->arena = arena;
    if (res) {
        memset(res, 0, sizeof(*res));
    }
}

const char *lrc_dx_ctx_header(const LrcDxCtx *ctx, const char *name) {
    if (!ctx || !ctx->req) return NULL;
    return lrc_dx_header_get(ctx->req, name);
}

int lrc_dx_ctx_query_int(const LrcDxCtx *ctx, const char *key, int fallback, int *out_val) {
    if (!ctx || !ctx->req) {
        if (out_val) *out_val = fallback;
        return 0;
    }
    return lrc_dx_query_int(ctx->req->query_raw, key, fallback, out_val);
}

int lrc_dx_ctx_json_ok(LrcDxCtx *ctx, int status, const char *key, const char *val) {
    if (!ctx || !ctx->res) return -1;
    LrcDxBuf b;
    lrc_dx_buf_init(&b, ctx->scratch, sizeof(ctx->scratch));

    if (lrc_dx_buf_append_cstr(&b, "{\"ok\":true,") != 0 ||
        lrc_dx_buf_append_json_str(&b, key ? key : "data") != 0 ||
        lrc_dx_buf_append_cstr(&b, ":") != 0 ||
        lrc_dx_buf_append_json_str(&b, val ? val : "") != 0 ||
        lrc_dx_buf_append_cstr(&b, "}") != 0 ||
        b.overflow) {
        return lrc_dx_ctx_json_err(ctx, 500, "response_overflow", "JSON payload exceeded scratch buffer");
    }

    finalize_response(ctx->res, status, "application/json; charset=utf-8", b.data);
    return 0;
}

int lrc_dx_ctx_json_err(LrcDxCtx *ctx, int status, const char *code, const char *msg) {
    if (!ctx || !ctx->res) return status > 0 ? status : 500;
    LrcDxBuf b;
    lrc_dx_buf_init(&b, ctx->scratch, sizeof(ctx->scratch));

    lrc_dx_buf_append_cstr(&b, "{\"ok\":false,\"error\":");
    lrc_dx_buf_append_json_str(&b, code ? code : "error");
    lrc_dx_buf_append_cstr(&b, ",\"message\":");
    lrc_dx_buf_append_json_str(&b, msg ? msg : "");
    lrc_dx_buf_append_cstr(&b, "}");

    finalize_response(ctx->res, status > 0 ? status : 500, "application/json; charset=utf-8", b.data);
    return status > 0 ? status : 500;
}
