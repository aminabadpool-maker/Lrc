#ifndef LRC_DX_PIPELINE_H
#define LRC_DX_PIPELINE_H

#include <stddef.h>
#include "lrc_dx_ctx.h"
#include "lrc_dx_audit.h"

#define LRC_DX_MAX_CHAIN_STAGE 16

typedef int (*LrcDxChainStageFn)(LrcDxCtx *ctx, void *user_data);

typedef struct {
    LrcDxChainStageFn fn;
    void *user_data;
    const char *name;
} LrcDxChainStage;

typedef struct {
    LrcDxChainStage stages[LRC_DX_MAX_CHAIN_STAGE];
    size_t count;
    unsigned long short_circuits;
} LrcDxChain;

void lrc_dx_chain_init(LrcDxChain *p);
int lrc_dx_chain_add(LrcDxChain *p, const char *name, LrcDxChainStageFn fn, void *user_data);
int lrc_dx_chain_run(LrcDxChain *p, LrcDxCtx *ctx, const char *method, const char *path,
                       LrcDxAuditLog *audit);

#endif
