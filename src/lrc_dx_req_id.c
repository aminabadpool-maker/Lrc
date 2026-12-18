#include "lrc_dx_req_id.h"
#include <stdio.h>
#include <string.h>

static int valid_id(const char *s) {
    if (!s || s[0] == '\0') return 0;
    size_t n = 0;
    for (; s[n] != '\0'; ++n) {
        if (n >= LRC_DX_REQ_ID_CAP - 1) return 0;
        unsigned char c = (unsigned char)s[n];
        int ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                 (c >= '0' && c <= '9') || c == '-' || c == '_';
        if (!ok) return 0;
    }
    return 1;
}

void lrc_dx_req_id_gen_init(LrcDxReqIdGen *g, unsigned long long seed) {
    if (!g) return;
    g->counter = seed ? seed : 1ULL;
    g->last_id[0] = '\0';
}

int lrc_dx_req_id_resolve(LrcDxReqIdGen *g, LrcDxCtx *ctx, char *out, size_t out_cap) {
    if (!g || !out || out_cap == 0) return -1;
    const char *incoming = ctx ? lrc_dx_ctx_header(ctx, "X-Request-Id") : NULL;
    if (valid_id(incoming)) {
        snprintf(out, out_cap, "%s", incoming);
    } else {
        unsigned long long seq = g->counter++;
        snprintf(out, out_cap, "req-%016llx", seq);
    }
    snprintf(g->last_id, sizeof(g->last_id), "%s", out);
    return 0;
}

int lrc_dx_req_id_attach(LrcDxReqIdGen *g, LrcDxCtx *ctx) {
    if (!g || !ctx || !ctx->res) return -1;
    char id[LRC_DX_REQ_ID_CAP];
    if (lrc_dx_req_id_resolve(g, ctx, id, sizeof(id)) != 0) return -1;

    char line[128];
    snprintf(line, sizeof(line), "X-Request-Id: %s\r\n", id);
    size_t cur = strlen(ctx->res->extra_headers);
    size_t cap = sizeof(ctx->res->extra_headers);
    size_t len = strlen(line);
    if (cur + len + 1 >= cap) return -1;
    memcpy(ctx->res->extra_headers + cur, line, len);
    ctx->res->extra_headers[cur + len] = '\0';
    return 0;
}
