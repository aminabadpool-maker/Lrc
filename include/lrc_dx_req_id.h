#ifndef LRC_DX_REQ_ID_H
#define LRC_DX_REQ_ID_H

#include <stddef.h>
#include "lrc_dx_ctx.h"

#define LRC_DX_REQ_ID_CAP 64

typedef struct {
    unsigned long long counter;
    char last_id[LRC_DX_REQ_ID_CAP];
} LrcDxReqIdGen;

void lrc_dx_req_id_gen_init(LrcDxReqIdGen *g, unsigned long long seed);
int lrc_dx_req_id_resolve(LrcDxReqIdGen *g, LrcDxCtx *ctx, char *out, size_t out_cap);
int lrc_dx_req_id_attach(LrcDxReqIdGen *g, LrcDxCtx *ctx);

#endif
