#include "lrc_dx_json_obj.h"
#include <stdio.h>
#include <string.h>

void lrc_dx_jobj_init(LrcDxJsonObj *obj, char *storage, size_t cap) {
    if (!obj) return;
    memset(obj, 0, sizeof(*obj));
    if (!storage || cap < 4) {
        obj->failed = 1;
        return;
    }
    lrc_dx_buf_init(&obj->buf, storage, cap);
    if (lrc_dx_buf_append_cstr(&obj->buf, "{\"ok\":true,\"data\":{") != 0) {
        obj->failed = 1;
    }
}

static int prep_field(LrcDxJsonObj *obj, const char *key) {
    if (!obj || obj->failed || !key) return -1;
    if (obj->field_count > 0 && lrc_dx_buf_append_cstr(&obj->buf, ",") != 0) {
        obj->failed = 1;
        return -1;
    }
    if (lrc_dx_buf_append_json_str(&obj->buf, key) != 0 ||
        lrc_dx_buf_append_cstr(&obj->buf, ":") != 0) {
        obj->failed = 1;
        return -1;
    }
    return 0;
}

int lrc_dx_jobj_kv_str(LrcDxJsonObj *obj, const char *key, const char *val) {
    if (prep_field(obj, key) != 0) return -1;
    if (lrc_dx_buf_append_json_str(&obj->buf, val ? val : "") != 0 || obj->buf.overflow) {
        obj->failed = 1;
        return -1;
    }
    obj->field_count += 1;
    return 0;
}

int lrc_dx_jobj_kv_int(LrcDxJsonObj *obj, const char *key, long val) {
    if (prep_field(obj, key) != 0) return -1;
    char num[64];
    snprintf(num, sizeof(num), "%ld", val);
    if (lrc_dx_buf_append_cstr(&obj->buf, num) != 0 || obj->buf.overflow) {
        obj->failed = 1;
        return -1;
    }
    obj->field_count += 1;
    return 0;
}

int lrc_dx_jobj_finish(LrcDxJsonObj *obj, LrcDxCtx *ctx, int status) {
    if (!obj || !ctx || !ctx->res) return -1;
    if (obj->failed || lrc_dx_buf_append_cstr(&obj->buf, "}}") != 0 || obj->buf.overflow) {
        return lrc_dx_ctx_json_err(ctx, 500, "json_obj_overflow", "object exceeded scratch buffer");
    }

    char saved_extra[sizeof(ctx->res->extra_headers)];
    memcpy(saved_extra, ctx->res->extra_headers, sizeof(saved_extra));
    saved_extra[sizeof(saved_extra) - 1] = '\0';
    memset(ctx->res, 0, sizeof(*ctx->res));
    memcpy(ctx->res->extra_headers, saved_extra, sizeof(ctx->res->extra_headers));

    ctx->res->status = status;
    snprintf(ctx->res->content_type, sizeof(ctx->res->content_type), "application/json; charset=utf-8");
    ctx->res->body = obj->buf.data;
    ctx->res->body_len = strlen(ctx->res->body);
    return 0;
}
