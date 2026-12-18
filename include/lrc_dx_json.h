#ifndef LRC_DX_JSON_H
#define LRC_DX_JSON_H

#include <stddef.h>
#include "lrc_dx_ctx.h"

int lrc_dx_ctx_json_meta_item(LrcDxCtx *ctx, int status, const char *key, const char *val, int page, int per_page);
int lrc_dx_ctx_json_array_str(LrcDxCtx *ctx, int status, const char *key, const char *const *items, size_t count);

#endif
