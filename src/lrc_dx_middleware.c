#include "lrc_dx_middleware.h"
#include <stdio.h>
#include <string.h>

static void append_extra_header(LrcResponse *res, const char *line) {
    if (!res || !line || line[0] == '\0') return;
    size_t cur = strlen(res->extra_headers);
    size_t cap = sizeof(res->extra_headers);
    if (cur + 1 >= cap) return;
    size_t rem = cap - cur - 1;
    size_t len = strlen(line);
    if (len > rem) len = rem;
    memcpy(res->extra_headers + cur, line, len);
    res->extra_headers[cur + len] = '\0';
}

void lrc_dx_rl_init(LrcDxRateLimiter *rl, int max_requests, const char *allowed_origin) {
    if (!rl) return;
    rl->max_requests = max_requests > 0 ? max_requests : 60;
    rl->window_tokens = rl->max_requests;
    rl->remaining = rl->max_requests;
    rl->allowed_origin = allowed_origin ? allowed_origin : "*";
}

void lrc_dx_rl_reset_window(LrcDxRateLimiter *rl) {
    if (!rl) return;
    rl->window_tokens = rl->max_requests;
    rl->remaining = rl->max_requests;
}

int lrc_dx_mw_cors_and_id(LrcDxCtx *ctx, const char *allowed_origin, const char *req_id) {
    if (!ctx || !ctx->res) return -1;
    char hdr[256];
    snprintf(hdr, sizeof(hdr), "Access-Control-Allow-Origin: %s\r\n",
             allowed_origin ? allowed_origin : "*");
    append_extra_header(ctx->res, hdr);

    const char *rid = req_id;
    if (!rid || rid[0] == '\0') {
        rid = lrc_dx_ctx_header(ctx, "X-Request-Id");
    }
    if (rid && rid[0] != '\0') {
        snprintf(hdr, sizeof(hdr), "X-Request-Id: %s\r\n", rid);
        append_extra_header(ctx->res, hdr);
    }
    return 0;
}

int lrc_dx_mw_rate_limit(LrcDxCtx *ctx, LrcDxRateLimiter *rl) {
    if (!ctx || !rl) return -1;
    if (rl->remaining <= 0) {
        lrc_dx_ctx_json_err(ctx, 429, "rate_limited", "Too many requests");
        return 429;
    }
    rl->remaining -= 1;
    return 0;
}
