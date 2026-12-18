#ifndef LRC_DX_JSON_OBJ_H
#define LRC_DX_JSON_OBJ_H

#include <stddef.h>
#include "lrc_dx_ctx.h"

typedef struct {
    LrcDxBuf buf;
    int field_count;
    int failed;
} LrcDxJsonObj;

void lrc_dx_jobj_init(LrcDxJsonObj *obj, char *storage, size_t cap);
int lrc_dx_jobj_kv_str(LrcDxJsonObj *obj, const char *key, const char *val);
int lrc_dx_jobj_kv_int(LrcDxJsonObj *obj, const char *key, long val);
int lrc_dx_jobj_finish(LrcDxJsonObj *obj, LrcDxCtx *ctx, int status);

#endif
