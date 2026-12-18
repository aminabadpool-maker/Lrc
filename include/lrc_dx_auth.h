#ifndef LRC_DX_AUTH_H
#define LRC_DX_AUTH_H

#include "lrc_dx_ctx.h"

int lrc_dx_auth_check_bearer_exact(LrcDxCtx *ctx, const char *expected_token);
int lrc_dx_auth_require_header_eq(LrcDxCtx *ctx, const char *header_name, const char *expected_val);

#endif
