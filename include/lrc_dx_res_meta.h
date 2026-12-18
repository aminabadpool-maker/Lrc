#ifndef LRC_DX_RES_META_H
#define LRC_DX_RES_META_H

#include <stddef.h>
#include "lrc_dx_ctx.h"

int lrc_dx_res_set_cache_control(LrcDxCtx *ctx, const char *directive);
int lrc_dx_res_set_etag_bytes(LrcDxCtx *ctx, const void *data, size_t len);
int lrc_dx_res_etag_matches(const LrcDxCtx *ctx, const char *etag_quoted);

#endif
