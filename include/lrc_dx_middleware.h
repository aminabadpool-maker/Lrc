#ifndef LRC_DX_MIDDLEWARE_H
#define LRC_DX_MIDDLEWARE_H

#include <stddef.h>
#include "lrc_dx_ctx.h"

typedef struct {
    int max_requests;
    int window_tokens;
    int remaining;
    const char *allowed_origin;
} LrcDxRateLimiter;

void lrc_dx_rl_init(LrcDxRateLimiter *rl, int max_requests, const char *allowed_origin);
void lrc_dx_rl_reset_window(LrcDxRateLimiter *rl);
int lrc_dx_mw_cors_and_id(LrcDxCtx *ctx, const char *allowed_origin, const char *req_id);
int lrc_dx_mw_rate_limit(LrcDxCtx *ctx, LrcDxRateLimiter *rl);

#endif
