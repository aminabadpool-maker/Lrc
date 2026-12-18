#ifndef LRC_DX_VALIDATE_H
#define LRC_DX_VALIDATE_H

#include <stddef.h>
#include "lrc_dx_ctx.h"

int lrc_dx_require_bearer(const LrcDxCtx *ctx, const char **out_token);
int lrc_dx_require_json_body(const LrcDxCtx *ctx, size_t max_bytes);
int lrc_dx_query_range_int(const LrcDxCtx *ctx, const char *key, int min_v, int max_v, int fallback, int *out_v);
int lrc_dx_str_non_empty_max(const char *s, size_t max_len);

#endif
