#include "lrc_dx_res_meta.h"
#include <stdio.h>
#include <string.h>

static unsigned long long fnv1a_bytes(const unsigned char *p, size_t len) {
    unsigned long long h = 1469598103934665603ULL;
    for (size_t i = 0; i < len; ++i) {
        h ^= p[i];
        h *= 1099511628211ULL;
    }
    return h;
}

static int append_hdr(LrcResponse *res, const char *line) {
    if (!res || !line) return -1;
    size_t cur = strlen(res->extra_headers);
    size_t cap = sizeof(res->extra_headers);
    size_t len = strlen(line);
    if (cur + len + 1 >= cap) return -1;
    memcpy(res->extra_headers + cur, line, len);
    res->extra_headers[cur + len] = '\0';
    return 0;
}

int lrc_dx_res_set_cache_control(LrcDxCtx *ctx, const char *directive) {
    if (!ctx || !ctx->res || !directive || directive[0] == '\0') return -1;
    char line[160];
    snprintf(line, sizeof(line), "Cache-Control: %s\r\n", directive);
    return append_hdr(ctx->res, line);
}

int lrc_dx_res_set_etag_bytes(LrcDxCtx *ctx, const void *data, size_t len) {
    if (!ctx || !ctx->res || (!data && len > 0)) return -1;
    unsigned long long h = fnv1a_bytes((const unsigned char *)data, len);
    char line[96];
    snprintf(line, sizeof(line), "ETag: \"lrc-%016llx\"\r\n", h);
    return append_hdr(ctx->res, line);
}

int lrc_dx_res_etag_matches(const LrcDxCtx *ctx, const char *etag_quoted) {
    if (!ctx || !etag_quoted || etag_quoted[0] == '\0') return 0;
    const char *inm = lrc_dx_ctx_header(ctx, "If-None-Match");
    if (!inm) return 0;
    return strcmp(inm, etag_quoted) == 0;
}
