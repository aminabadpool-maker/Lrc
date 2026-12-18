#ifndef LRC_DX_GUARD_H
#define LRC_DX_GUARD_H

#include <stddef.h>
#include "lrc_dx.h"

const char *lrc_dx_header_get(const LrcRequest *req, const char *name);
int         lrc_dx_header_equals_ci(const LrcRequest *req, const char *name, const char *expected);
int         lrc_dx_req_has_json_ct(const LrcRequest *req);
int         lrc_dx_abort_json(LrcResponse *res, int status, const char *code, const char *msg);
int         lrc_dx_reply_kv_safe(LrcResponse *res, int status, const char *key, const char *val);

#endif
