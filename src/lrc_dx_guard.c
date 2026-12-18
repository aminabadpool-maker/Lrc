#include "lrc_dx_guard.h"
#include <ctype.h>
#include <stdio.h>
#include <string.h>

static int str_eq_ci(const char *a, const char *b) {
    if (!a || !b) return 0;
    while (*a && *b) {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return 0;
        ++a;
        ++b;
    }
    return *a == '\0' && *b == '\0';
}

const char *lrc_dx_header_get(const LrcRequest *req, const char *name) {
    if (!req || !name || name[0] == '\0') return NULL;
    for (size_t i = 0; i < req->header_count; ++i) {
        if (str_eq_ci(req->headers[i].key, name)) {
            return req->headers[i].val;
        }
    }
    return NULL;
}

int lrc_dx_header_equals_ci(const LrcRequest *req, const char *name, const char *expected) {
    const char *v = lrc_dx_header_get(req, name);
    if (!v || !expected) return 0;
    return str_eq_ci(v, expected);
}

int lrc_dx_req_has_json_ct(const LrcRequest *req) {
    const char *ct = lrc_dx_header_get(req, "Content-Type");
    if (!ct) return 0;
    return strncmp(ct, "application/json", 16) == 0;
}

int lrc_dx_abort_json(LrcResponse *res, int status, const char *code, const char *msg) {
    if (!res) return status > 0 ? status : 500;
    lrc_dx_reply_err(res, status, code, msg);
    return status > 0 ? status : 500;
}

int lrc_dx_reply_kv_safe(LrcResponse *res, int status, const char *key, const char *val) {
    if (!res) return -1;
    char body[2048];
    LrcDxBuf b;
    lrc_dx_buf_init(&b, body, sizeof(body));

    if (lrc_dx_buf_append_cstr(&b, "{\"ok\":true,") != 0 ||
        lrc_dx_buf_append_json_str(&b, key ? key : "data") != 0 ||
        lrc_dx_buf_append_cstr(&b, ":") != 0 ||
        lrc_dx_buf_append_json_str(&b, val ? val : "") != 0 ||
        lrc_dx_buf_append_cstr(&b, "}") != 0 ||
        b.overflow) {
        lrc_dx_reply_err(res, 500, "response_overflow", "JSON payload exceeded safe buffer");
        return -1;
    }

    lrc_json(res, status, b.data);
    return 0;
}
