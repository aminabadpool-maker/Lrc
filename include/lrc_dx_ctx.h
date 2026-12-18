#ifndef LRC_DX_CTX_H
#define LRC_DX_CTX_H

#include <stddef.h>
#include "lrc_dx_guard.h"

typedef struct {
    const LrcRequest *req;
    LrcResponse *res;
    LrcArena *arena;
    char scratch[2048];
} LrcDxCtx;

void lrc_dx_ctx_init(LrcDxCtx *ctx, const LrcRequest *req, LrcResponse *res, LrcArena *arena);
const char *lrc_dx_ctx_header(const LrcDxCtx *ctx, const char *name);
int lrc_dx_ctx_query_int(const LrcDxCtx *ctx, const char *key, int fallback, int *out_val);
int lrc_dx_ctx_json_ok(LrcDxCtx *ctx, int status, const char *key, const char *val);
int lrc_dx_ctx_json_err(LrcDxCtx *ctx, int status, const char *code, const char *msg);

#endif
