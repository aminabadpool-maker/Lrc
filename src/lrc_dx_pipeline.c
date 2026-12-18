#include "lrc_dx_pipeline.h"
#include <string.h>

void lrc_dx_chain_init(LrcDxChain *p) {
    if (!p) return;
    memset(p, 0, sizeof(*p));
}

int lrc_dx_chain_add(LrcDxChain *p, const char *name, LrcDxChainStageFn fn, void *user_data) {
    if (!p || !fn || p->count >= LRC_DX_MAX_CHAIN_STAGE) return -1;
    p->stages[p->count].name = name ? name : "stage";
    p->stages[p->count].fn = fn;
    p->stages[p->count].user_data = user_data;
    p->count += 1;
    return 0;
}

int lrc_dx_chain_run(LrcDxChain *p, LrcDxCtx *ctx, const char *method, const char *path,
                       LrcDxAuditLog *audit) {
    if (!p || !ctx || !ctx->res) return -1;
    int last_rc = 0;
    for (size_t i = 0; i < p->count; ++i) {
        last_rc = p->stages[i].fn(ctx, p->stages[i].user_data);
        if (last_rc != 0 || ctx->res->status >= 400) {
            p->short_circuits += 1;
            break;
        }
    }
    int final_status = ctx->res->status ? ctx->res->status : (last_rc == 0 ? 200 : 500);
    if (audit) {
        lrc_dx_audit_record(audit, method, path, final_status);
    }
    return last_rc;
}
