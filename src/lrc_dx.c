#include "lrc_dx.h"
#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void lrc_dx_buf_init(LrcDxBuf *b, char *storage, size_t cap) {
    if (!b) return;
    b->data = storage;
    b->cap = (storage && cap > 0) ? cap : 0;
    b->len = 0;
    b->overflow = 0;
    if (b->cap > 0) b->data[0] = '\0';
}

int lrc_dx_buf_append(LrcDxBuf *b, const char *s, size_t len) {
    if (!b || !b->data || b->cap == 0 || !s) return -1;
    if (b->overflow) return -1;
    if (len >= b->cap - b->len) {
        size_t avail = (b->cap - 1) - b->len;
        memcpy(b->data + b->len, s, avail);
        b->len += avail;
        b->data[b->len] = '\0';
        b->overflow = 1;
        return -1;
    }
    memcpy(b->data + b->len, s, len);
    b->len += len;
    b->data[b->len] = '\0';
    return 0;
}

int lrc_dx_buf_append_cstr(LrcDxBuf *b, const char *s) {
    if (!s) return -1;
    return lrc_dx_buf_append(b, s, strlen(s));
}

int lrc_dx_buf_append_json_str(LrcDxBuf *b, const char *s) {
    if (!b || !s) return -1;
    if (lrc_dx_buf_append_cstr(b, "\"") != 0) return -1;
    for (const unsigned char *p = (const unsigned char *)s; *p; ++p) {
        unsigned char c = *p;
        if (c == '"' || c == '\\') {
            char esc[2] = {'\\', (char)c};
            if (lrc_dx_buf_append(b, esc, 2) != 0) return -1;
        } else if (c == '\n') {
            if (lrc_dx_buf_append_cstr(b, "\\n") != 0) return -1;
        } else if (c == '\r') {
            if (lrc_dx_buf_append_cstr(b, "\\r") != 0) return -1;
        } else if (c == '\t') {
            if (lrc_dx_buf_append_cstr(b, "\\t") != 0) return -1;
        } else if (c < 0x20) {
            char tmp[8];
            int n = snprintf(tmp, sizeof(tmp), "\\u%04x", (unsigned)c);
            if (n <= 0 || lrc_dx_buf_append(b, tmp, (size_t)n) != 0) return -1;
        } else {
            if (lrc_dx_buf_append(b, (const char *)&c, 1) != 0) return -1;
        }
    }
    return lrc_dx_buf_append_cstr(b, "\"");
}

static int hex_val(unsigned char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
    if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
    return -1;
}

const char *lrc_dx_query_get(const char *query, const char *key, char *out, size_t out_cap) {
    if (!query || !key || !out || out_cap == 0) return NULL;
    out[0] = '\0';
    size_t klen = strlen(key);
    if (klen == 0) return NULL;

    const char *p = query;
    while (*p) {
        const char *amp = strchr(p, '&');
        size_t seg_len = amp ? (size_t)(amp - p) : strlen(p);
        const char *eq = memchr(p, '=', seg_len);
        if (eq) {
            size_t name_len = (size_t)(eq - p);
            if (name_len == klen && strncmp(p, key, klen) == 0) {
                const char *val = eq + 1;
                size_t vlen = seg_len - name_len - 1;
                size_t o = 0;
                for (size_t i = 0; i < vlen && o + 1 < out_cap; ++i) {
                    if (val[i] == '+') {
                        out[o++] = ' ';
                    } else if (val[i] == '%' && i + 2 < vlen) {
                        int hi = hex_val((unsigned char)val[i + 1]);
                        int lo = hex_val((unsigned char)val[i + 2]);
                        if (hi >= 0 && lo >= 0) {
                            out[o++] = (char)((hi << 4) | lo);
                            i += 2;
                            continue;
                        }
                        out[o++] = val[i];
                    } else {
                        out[o++] = val[i];
                    }
                }
                out[o] = '\0';
                return out;
            }
        }
        if (!amp) break;
        p = amp + 1;
    }
    return NULL;
}

int lrc_dx_query_int(const char *query, const char *key, int fallback, int *out_val) {
    if (!out_val) return -1;
    *out_val = fallback;
    char buf[32];
    if (!lrc_dx_query_get(query, key, buf, sizeof(buf))) return 0;
    if (buf[0] == '\0') return -1;

    errno = 0;
    char *end = NULL;
    long v = strtol(buf, &end, 10);
    if (errno != 0 || end == buf || *end != '\0') return -1;
    if (v < -2147483648L || v > 2147483647L) return -1;
    *out_val = (int)v;
    return 1;
}

void lrc_dx_reply_err(LrcResponse *res, int status, const char *code, const char *msg) {
    if (!res) return;
    char body[512];
    LrcDxBuf b;
    lrc_dx_buf_init(&b, body, sizeof(body));
    lrc_dx_buf_append_cstr(&b, "{\"ok\":false,\"error\":");
    lrc_dx_buf_append_json_str(&b, code ? code : "error");
    lrc_dx_buf_append_cstr(&b, ",\"message\":");
    lrc_dx_buf_append_json_str(&b, msg ? msg : "");
    lrc_dx_buf_append_cstr(&b, "}");
    lrc_json(res, status, b.data);
}

void lrc_dx_reply_json_kv_str(LrcResponse *res, int status, const char *k, const char *v) {
    if (!res) return;
    char body[512];
    LrcDxBuf b;
    lrc_dx_buf_init(&b, body, sizeof(body));
    lrc_dx_buf_append_cstr(&b, "{\"ok\":true,");
    lrc_dx_buf_append_json_str(&b, k ? k : "data");
    lrc_dx_buf_append_cstr(&b, ":");
    lrc_dx_buf_append_json_str(&b, v ? v : "");
    lrc_dx_buf_append_cstr(&b, "}");
    lrc_json(res, status, b.data);
}

int lrc_dx_run_pipeline(const LrcDxPipeline *p, const LrcRequest *req, LrcResponse *res, LrcArena *arena) {
    if (!p || !req || !res) return 400;
    for (size_t i = 0; i < p->mw_count; ++i) {
        if (!p->mws[i]) continue;
        int rc = p->mws[i](req, res, arena, p->ctx);
        if (rc != 0) return rc;
    }
    if (p->handler) {
        p->handler(req, res, arena, p->ctx);
    }
    return 0;
}
