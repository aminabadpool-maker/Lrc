#ifndef LRC_DX_SEC_HDR_H
#define LRC_DX_SEC_HDR_H

#include "lrc_dx_ctx.h"

typedef struct {
    int nosniff;
    int deny_frame;
    int strict_referrer;
    int no_cache_api;
} LrcDxSecPolicy;

LrcDxSecPolicy lrc_dx_sec_policy_default(void);
int lrc_dx_sec_apply(const LrcDxSecPolicy *pol, LrcDxCtx *ctx);

#endif
