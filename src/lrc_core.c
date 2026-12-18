#include "lrc.h"
#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
void *lrc_arena_alloc(LrcArena *a, size_t n) {
    if (!a || !a->buf || n == 0) return NULL;
    size_t aligned = (n + 7u) & ~7u;
    if (aligned < n || a->offset + aligned > a->cap) return NULL;
    void *p = a->buf + a->offset; a->offset += aligned; a->alloc_count++; return p;
}
char *lrc_arena_printf(LrcArena *a, const char *fmt, ...) {
    va_list args; va_start(args, fmt); va_list copy; va_copy(copy, args);
    int needed = vsnprintf(NULL, 0, fmt, copy); va_end(copy);
    if (needed < 0) { va_end(args); return NULL; }
    char *buf = lrc_arena_alloc(a, (size_t)needed + 1);
    if (!buf) { va_end(args); return NULL; }
    vsnprintf(buf, (size_t)needed + 1, fmt, args); va_end(args); return buf;
}
static int hex_val(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
    if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
    return -1;
}
void lrc_url_decode(const char *src, size_t len, char *dst, size_t dst_cap) {
    if (!dst || dst_cap == 0) return; if (!src && len > 0) { dst[0] = '\0'; return; } size_t o = 0;
    for (size_t i = 0; i < len && o + 1 < dst_cap; i++) {
        if (src[i] == '%' && i + 2 < len) {
            int hi = hex_val(src[i + 1]), lo = hex_val(src[i + 2]);
            if (hi >= 0 && lo >= 0) { dst[o++] = (char)((hi << 4) | lo); i += 2; continue; }
        } else if (src[i] == '+') { dst[o++] = ' '; continue; }
        dst[o++] = src[i];
    }
    dst[o] = '\0';
}
static int str_ieq(const char *a, const char *b) {
    while (*a && *b) { if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return 0; a++; b++; }
    return *a == *b;
}
const char *lrc_param(const LrcRequest *req, const char *key) {
    for (size_t i = 0; req && i < req->param_count; i++) if (strcmp(req->params[i].key, key) == 0) return req->params[i].val;
    return NULL;
}
const char *lrc_header(const LrcRequest *req, const char *key) {
    for (size_t i = 0; req && i < req->header_count; i++) if (str_ieq(req->headers[i].key, key)) return req->headers[i].val;
    return NULL;
}
const char *lrc_query(const LrcRequest *req, const char *key) {
    for (size_t i = 0; req && i < req->query_count; i++) if (strcmp(req->query[i].key, key) == 0) return req->query[i].val;
    return NULL;
}
void lrc_json(LrcResponse *res, int status, const char *json_body) {
    res->status = status; snprintf(res->content_type, sizeof(res->content_type), "application/json");
    res->body = json_body ? json_body : "{}"; res->body_len = strlen(res->body);
}
void lrc_text(LrcResponse *res, int status, const char *text_body) {
    res->status = status; snprintf(res->content_type, sizeof(res->content_type), "text/plain");
    res->body = text_body ? text_body : ""; res->body_len = strlen(res->body);
}
