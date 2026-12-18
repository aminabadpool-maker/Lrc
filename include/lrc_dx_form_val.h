#ifndef LRC_DX_FORM_VAL_H
#define LRC_DX_FORM_VAL_H

#include <stddef.h>
#include "lrc_dx_ctx.h"
#include "lrc_dx_status.h"

#define LRC_DX_VAL_MAX_ERRS 8

typedef struct {
    char field[32];
    char code[32];
} LrcDxFieldErr;

typedef struct {
    LrcDxFieldErr errs[LRC_DX_VAL_MAX_ERRS];
    size_t count;
} LrcDxValReport;

void lrc_dx_val_init(LrcDxValReport *rep);
int lrc_dx_val_str_len(LrcDxValReport *rep, const char *field, const char *val,
                       size_t min_len, size_t max_len);
int lrc_dx_val_slug(LrcDxValReport *rep, const char *field, const char *val, size_t max_len);
int lrc_dx_val_int_range(LrcDxValReport *rep, const char *field, long val, long min_v, long max_v);
int lrc_dx_val_is_ok(const LrcDxValReport *rep);
int lrc_dx_val_respond_if_err(const LrcDxValReport *rep, LrcDxCtx *ctx);

#endif
