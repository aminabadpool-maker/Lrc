#include "lrc_dx_query_ex.h"
#include <stdio.h>
#include <string.h>

static int hex_val(unsigned char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
    if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
    return -1;
}

size_t lrc_dx_url_decode_copy(const char *src, char *dst, size_t dst_cap) {
    if (!dst || dst_cap == 0) return 0;
    dst[0] = '\0';
    if (!src) return 0;

    size_t w = 0;
    for (size_t i = 0; src[i] != '\0' && w + 1 < dst_cap; ++i) {
        if (src[i] == '+') {
            dst[w++] = ' ';
        } else if (src[i] == '%' && src[i + 1] && src[i + 2]) {
            int hi = hex_val((unsigned char)src[i + 1]);
            int lo = hex_val((unsigned char)src[i + 2]);
            if (hi >= 0 && lo >= 0) {
                dst[w++] = (char)((hi << 4) | lo);
                i += 2;
            } else {
                dst[w++] = src[i];
            }
        } else {
            dst[w++] = src[i];
        }
    }
    dst[w] = '\0';
    return w;
}

int lrc_dx_query_get_str(const char *query, const char *key, char *out, size_t out_cap) {
    if (!out || out_cap == 0) return 0;
    out[0] = '\0';
    if (!query || !key || key[0] == '\0') return 0;

    size_t klen = strlen(key);
    const char *p = query;
    while (*p) {
        const char *amp = strchr(p, '&');
        size_t seg_len = amp ? (size_t)(amp - p) : strlen(p);
        const char *eq = memchr(p, '=', seg_len);
        if (eq) {
            size_t cur_klen = (size_t)(eq - p);
            if (cur_klen == klen && strncmp(p, key, klen) == 0) {
                size_t vlen = seg_len - cur_klen - 1;
                char raw_val[512];
                if (vlen >= sizeof(raw_val)) vlen = sizeof(raw_val) - 1;
                memcpy(raw_val, eq + 1, vlen);
                raw_val[vlen] = '\0';
                lrc_dx_url_decode_copy(raw_val, out, out_cap);
                return 1;
            }
        }
        if (!amp) break;
        p = amp + 1;
    }
    return 0;
}

LrcDxPageMeta lrc_dx_page_meta_calc(int page, int per_page, int total) {
    LrcDxPageMeta m;
    m.per_page = (per_page < 1) ? 10 : ((per_page > 100) ? 100 : per_page);
    m.total = (total < 0) ? 0 : total;
    m.total_pages = (m.total == 0) ? 1 : ((m.total + m.per_page - 1) / m.per_page);
    m.page = (page < 1) ? 1 : ((page > m.total_pages) ? m.total_pages : page);
    return m;
}

int lrc_dx_ctx_json_paged_ok(LrcDxCtx *ctx, int status, const char *key, const char *val, LrcDxPageMeta meta) {
    if (!ctx || !ctx->res) return -1;
    LrcDxBuf b;
    lrc_dx_buf_init(&b, ctx->scratch, sizeof(ctx->scratch));

    char meta_buf[192];
    snprintf(meta_buf, sizeof(meta_buf),
             "{\"page\":%d,\"per_page\":%d,\"total\":%d,\"total_pages\":%d}",
             meta.page, meta.per_page, meta.total, meta.total_pages);

    if (lrc_dx_buf_append_cstr(&b, "{\"ok\":true,\"meta\":") != 0 ||
        lrc_dx_buf_append_cstr(&b, meta_buf) != 0 ||
        lrc_dx_buf_append_cstr(&b, ",\"data\":{") != 0 ||
        lrc_dx_buf_append_json_str(&b, key ? key : "item") != 0 ||
        lrc_dx_buf_append_cstr(&b, ":") != 0 ||
        lrc_dx_buf_append_json_str(&b, val ? val : "") != 0 ||
        lrc_dx_buf_append_cstr(&b, "}}") != 0 ||
        b.overflow) {
        return lrc_dx_ctx_json_err(ctx, 500, "response_overflow", "paged payload exceeded scratch buffer");
    }

    char saved_extra[sizeof(ctx->res->extra_headers)];
    memcpy(saved_extra, ctx->res->extra_headers, sizeof(saved_extra));
    saved_extra[sizeof(saved_extra) - 1] = '\0';
    memset(ctx->res, 0, sizeof(*ctx->res));
    memcpy(ctx->res->extra_headers, saved_extra, sizeof(ctx->res->extra_headers));

    ctx->res->status = status;
    snprintf(ctx->res->content_type, sizeof(ctx->res->content_type), "application/json; charset=utf-8");
    ctx->res->body = ctx->scratch;
    ctx->res->body_len = strlen(ctx->res->body);
    return 0;
}
