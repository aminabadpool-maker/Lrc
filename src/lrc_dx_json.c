#include "lrc_dx_json.h"
#include <stdio.h>
#include <string.h>

static void set_json_resp(LrcDxCtx *ctx, int status, const char *body) {
    LrcResponse *res = ctx->res;
    char saved_extra[sizeof(res->extra_headers)];
    memcpy(saved_extra, res->extra_headers, sizeof(saved_extra));
    saved_extra[sizeof(saved_extra) - 1] = '\0';
    memset(res, 0, sizeof(*res));
    memcpy(res->extra_headers, saved_extra, sizeof(res->extra_headers));
    res->status = status;
    snprintf(res->content_type, sizeof(res->content_type), "application/json; charset=utf-8");
    res->body = body;
    res->body_len = strlen(body);
}

int lrc_dx_ctx_json_meta_item(LrcDxCtx *ctx, int status, const char *key, const char *val, int page, int per_page) {
    if (!ctx || !ctx->res) return -1;
    LrcDxBuf b;
    lrc_dx_buf_init(&b, ctx->scratch, sizeof(ctx->scratch));

    char meta[128];
    snprintf(meta, sizeof(meta), "{\"page\":%d,\"per_page\":%d}", page, per_page);

    if (lrc_dx_buf_append_cstr(&b, "{\"ok\":true,\"meta\":") != 0 ||
        lrc_dx_buf_append_cstr(&b, meta) != 0 ||
        lrc_dx_buf_append_cstr(&b, ",\"data\":{") != 0 ||
        lrc_dx_buf_append_json_str(&b, key ? key : "item") != 0 ||
        lrc_dx_buf_append_cstr(&b, ":") != 0 ||
        lrc_dx_buf_append_json_str(&b, val ? val : "") != 0 ||
        lrc_dx_buf_append_cstr(&b, "}}") != 0 ||
        b.overflow) {
        return lrc_dx_ctx_json_err(ctx, 500, "response_overflow", "meta payload exceeded scratch buffer");
    }

    set_json_resp(ctx, status, b.data);
    return 0;
}

int lrc_dx_ctx_json_array_str(LrcDxCtx *ctx, int status, const char *key, const char *const *items, size_t count) {
    if (!ctx || !ctx->res) return -1;
    LrcDxBuf b;
    lrc_dx_buf_init(&b, ctx->scratch, sizeof(ctx->scratch));

    if (lrc_dx_buf_append_cstr(&b, "{\"ok\":true,") != 0 ||
        lrc_dx_buf_append_json_str(&b, key ? key : "items") != 0 ||
        lrc_dx_buf_append_cstr(&b, ":[") != 0) {
        return lrc_dx_ctx_json_err(ctx, 500, "response_overflow", "array header overflow");
    }

    for (size_t i = 0; i < count; ++i) {
        if (i > 0 && lrc_dx_buf_append_cstr(&b, ",") != 0) {
            return lrc_dx_ctx_json_err(ctx, 500, "response_overflow", "array separator overflow");
        }
        if (lrc_dx_buf_append_json_str(&b, items && items[i] ? items[i] : "") != 0) {
            return lrc_dx_ctx_json_err(ctx, 500, "response_overflow", "array item overflow");
        }
    }

    if (lrc_dx_buf_append_cstr(&b, "]}") != 0 || b.overflow) {
        return lrc_dx_ctx_json_err(ctx, 500, "response_overflow", "array footer overflow");
    }

    set_json_resp(ctx, status, b.data);
    return 0;
}
