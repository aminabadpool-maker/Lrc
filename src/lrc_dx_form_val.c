#include "lrc_dx_form_val.h"
#include <stdio.h>
#include <string.h>

static void push_err(LrcDxValReport *rep, const char *field, const char *code) {
    if (!rep || rep->count >= LRC_DX_VAL_MAX_ERRS) return;
    LrcDxFieldErr *e = &rep->errs[rep->count++];
    snprintf(e->field, sizeof(e->field), "%s", field ? field : "field");
    snprintf(e->code, sizeof(e->code), "%s", code ? code : "invalid");
}

void lrc_dx_val_init(LrcDxValReport *rep) {
    if (!rep) return;
    memset(rep, 0, sizeof(*rep));
}

int lrc_dx_val_str_len(LrcDxValReport *rep, const char *field, const char *val,
                       size_t min_len, size_t max_len) {
    if (!val) {
        push_err(rep, field, "required");
        return 0;
    }
    size_t len = strlen(val);
    if (len < min_len) {
        push_err(rep, field, "too_short");
        return 0;
    }
    if (len > max_len) {
        push_err(rep, field, "too_long");
        return 0;
    }
    return 1;
}

int lrc_dx_val_slug(LrcDxValReport *rep, const char *field, const char *val, size_t max_len) {
    if (!val || val[0] == '\0') {
        push_err(rep, field, "required");
        return 0;
    }
    size_t i = 0;
    for (; val[i] != '\0'; ++i) {
        if (i >= max_len) {
            push_err(rep, field, "too_long");
            return 0;
        }
        unsigned char c = (unsigned char)val[i];
        int ok = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_';
        if (!ok) {
            push_err(rep, field, "bad_slug");
            return 0;
        }
    }
    return 1;
}

int lrc_dx_val_int_range(LrcDxValReport *rep, const char *field, long val, long min_v, long max_v) {
    if (val < min_v || val > max_v) {
        push_err(rep, field, "out_of_range");
        return 0;
    }
    return 1;
}

int lrc_dx_val_is_ok(const LrcDxValReport *rep) {
    return rep && rep->count == 0;
}

int lrc_dx_val_respond_if_err(const LrcDxValReport *rep, LrcDxCtx *ctx) {
    if (!rep || !ctx || rep->count == 0) return 0;
    char summary[256];
    size_t pos = 0;
    pos += (size_t)snprintf(summary + pos, sizeof(summary) - pos, "%s:%s",
                            rep->errs[0].field, rep->errs[0].code);
    for (size_t i = 1; i < rep->count && pos + 4 < sizeof(summary); ++i) {
        pos += (size_t)snprintf(summary + pos, sizeof(summary) - pos, ",%s:%s",
                                rep->errs[i].field, rep->errs[i].code);
    }
    return lrc_dx_ctx_json_err(ctx, LRC_DX_ERR_VALIDATION, "validation_failed", summary);
}
