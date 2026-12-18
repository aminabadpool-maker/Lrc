#include <errno.h>
#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <signal.h>
#define _POSIX_C_SOURCE 200809L
#include "lrc.h"
#include <arpa/inet.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
static void parse_query(const char *qs, LrcKV *out, size_t cap, size_t *cnt) {
    *cnt = 0; if (!qs || !*qs) return; const char *p = qs;
    while (*p && *cnt < cap) {
        const char *amp = strchr(p, '&'); size_t sl = amp ? (size_t)(amp - p) : strlen(p); const char *eq = memchr(p, '=', sl);
        LrcKV *kv = &out[*cnt];
        if (eq) { size_t kl = (size_t)(eq - p); if (kl >= sizeof(kv->key)) kl = sizeof(kv->key) - 1; memcpy(kv->key, p, kl); kv->key[kl] = '\0'; lrc_url_decode(eq + 1, sl - (size_t)(eq - p) - 1, kv->val, sizeof(kv->val)); }
        else { size_t kl = sl < sizeof(kv->key) - 1 ? sl : sizeof(kv->key) - 1; memcpy(kv->key, p, kl); kv->key[kl] = '\0'; kv->val[0] = '\0'; }
        (*cnt)++; if (!amp) break; p = amp + 1;
    }
}
static const char *lrc_find_crlf(const char *buf, size_t len) {
    if (!buf || len < 2) return NULL;
    for (size_t i = 0; i + 1 < len; i++) {
        if (buf[i] == '\r' && buf[i + 1] == '\n') return buf + i;
    }
    return NULL;
}

static int lrc_has_ctl_or_nul(const char *s, size_t len) {
    for (size_t i = 0; i < len; i++) {
        unsigned char c = (unsigned char)s[i];
        if (c == 0 || (c < 0x20 && c != '\t')) return 1;
    }

    return 0;
}

/* LRC_KIT_BODY_CAP_GUARD */
#ifndef LRC_MAX_REQ_BODY_BYTES
#define LRC_MAX_REQ_BODY_BYTES (16u * 1024u * 1024u)
#endif
static int lrc_body_len_exceeds_cap(size_t cl, size_t cap) {
    return cl > cap;
}

int lrc_parse_request(const char *raw, size_t raw_len, LrcRequest *req) {
    /* LRC_NUL_GUARD_V1 */
    if (!raw || raw_len == 0 || !req) return -1;
    if (memchr(raw, 0, raw_len) != NULL) return -1;
    const char *le = lrc_find_crlf(raw, raw_len); if (!le || (size_t)(le - raw) + 2 > raw_len) return -1;
    const char *s1 = memchr(raw, ' ', (size_t)(le - raw)); if (!s1) return -1;
    size_t ml = (size_t)(s1 - raw); if (ml == 0 || ml >= sizeof(req->method)) return -1; memcpy(req->method, raw, ml); req->method[ml] = '\0';
    const char *s2 = memchr(s1 + 1, ' ', (size_t)(le - (s1 + 1))); if (!s2) return -1;
    size_t ul = (size_t)(s2 - (s1 + 1)); if (ul == 0) return -1;
    char uri[512]; if (ul >= sizeof(uri)) ul = sizeof(uri) - 1; memcpy(uri, s1 + 1, ul); uri[ul] = '\0';
    char *q = strchr(uri, '?'); if (q) { *q = '\0'; snprintf(req->query_raw, sizeof(req->query_raw), "%s", q + 1); parse_query(req->query_raw, req->query, LRC_MAX_QUERY, &req->query_count); }
    lrc_url_decode(uri, strlen(uri), req->path, sizeof(req->path));
    size_t vl = (size_t)(le - (s2 + 1)); if (vl >= sizeof(req->version)) vl = sizeof(req->version) - 1; memcpy(req->version, s2 + 1, vl); req->version[vl] = '\0';
    const char *cur = le + 2;
    int seen_cl = 0, seen_te = 0;
    size_t first_cl = 0;
    while (cur < raw + raw_len) {
        size_t rem = (size_t)((raw + raw_len) - cur);
        const char *eol = lrc_find_crlf(cur, rem);
        if (!eol) return -1;
        if (eol == cur) { cur = eol + 2; break; }
        if (*cur == ' ' || *cur == '\t') return -1; /* reject obs-fold */
        const char *col = memchr(cur, ':', (size_t)(eol - cur));
        if (!col || col == cur) return -1;
        size_t kl = (size_t)(col - cur);
        const char *v = col + 1;
        while (v < eol && (*v == ' ' || *v == '\t')) v++;
        size_t vlen = (size_t)(eol - v);
        if (lrc_has_ctl_or_nul(cur, kl) || lrc_has_ctl_or_nul(v, vlen)) return -1;
        if (kl == 17 && strncasecmp(cur, "Transfer-Encoding", 17) == 0) {
            seen_te = 1;
        } else if (kl == 14 && strncasecmp(cur, "Content-Length", 14) == 0) {
            const char *d = v;
            size_t val = 0;
            int has_digit = 0;
            while (d < eol && isdigit((unsigned char)*d)) {
                size_t digit = (size_t)(*d - '0');
                has_digit = 1;
                if (val > (SIZE_MAX - digit) / 10u) return -1;
                val = val * 10u + digit;
                d++;
            }
            while (d < eol && (*d == ' ' || *d == '\t')) d++;
            if (!has_digit || d != eol) return -1;

    /* LRC_CL_HDR_REJECT_V1 */
    if (val > 8192u) return -1;
            if (!seen_cl) { seen_cl = 1; first_cl = val; }
            else if (first_cl != val) return -1;
        }
        if (req->header_count < LRC_MAX_HEADERS) {
            if (kl < sizeof(req->headers[0].key) && vlen < sizeof(req->headers[0].val)) {
                LrcKV *h = &req->headers[req->header_count++];
                memcpy(h->key, cur, kl); h->key[kl] = '\0';
                memcpy(h->val, v, vlen); h->val[vlen] = '\0';
            }
        }
        if ((size_t)(eol - raw) + 2 > raw_len) return -1;
        cur = eol + 2;
    }
    if (seen_cl && seen_te) return -1;
    if (seen_cl && lrc_body_len_exceeds_cap(first_cl, LRC_MAX_REQ_BODY_BYTES)) return -1;
    if (cur < raw + raw_len) { req->body = cur; req->body_len = (size_t)((raw + raw_len) - cur); }
    /* LRC_CL_CAP_REJECT_V1 */
    if (req->body_len > 8192u) return -1;

    return 0;
}
size_t lrc_build_http_response(const LrcResponse *res, char *out, size_t out_cap) {
    /* LRC_CT_CRLF_GUARD_V1 */
    if (!res || !out || out_cap == 0) return 0;
    for (const unsigned char *p = (const unsigned char *)res->content_type; *p; p++) {
        if (*p == '\r' || *p == '\n' || *p < 0x20u) return 0;
    }

    const char *st = (res->status == 200) ? "OK" : (res->status == 400) ? "Bad Request" : (res->status == 404) ? "Not Found" : (res->status == 405) ? "Method Not Allowed" : "Error";
    const char *ct = res->content_type[0] ? res->content_type : "application/json";
    int n = snprintf(out, out_cap, "HTTP/1.1 %d %s\r\nContent-Type: %s\r\nContent-Length: %zu\r\n%sConnection: close\r\n\r\n", res->status, st, ct, res->body_len, res->extra_headers);
    if (n < 0 || (size_t)n >= out_cap) return 0; size_t hlen = (size_t)n;
    if (res->extra_headers[0] && (strchr(res->extra_headers, '\r') || strchr(res->extra_headers, '\n'))) return 0;
    if (res->body && res->body_len > 0) { if (res->body_len >= out_cap || hlen > out_cap - 1 - res->body_len) return 0; memcpy(out + hlen, res->body, res->body_len); hlen += res->body_len; out[hlen] = '\0'; }
    return hlen;
}
int lrc_listen(LrcApp *app) {
    signal(SIGPIPE, SIG_IGN);
    int srv = socket(AF_INET, SOCK_STREAM, 0); if (srv < 0) return -1;
    int opt = 1; setsockopt(srv, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));
    struct sockaddr_in addr = {0}; addr.sin_family = AF_INET; addr.sin_addr.s_addr = htonl(INADDR_ANY); addr.sin_port = htons(app->port);
    if (bind(srv, (struct sockaddr *)&addr, sizeof(addr)) < 0 || listen(srv, app->backlog) < 0) { close(srv); return -1; }
    printf("Lrc v0.2 listening on http://0.0.0.0:%u\n", app->port);
    uint8_t *arena_mem = malloc(app->arena_size); if (!arena_mem) { close(srv); return -1; }
    char recv_buf[8192], resp_buf[16384];
    for (;;) {
        int cli = accept(srv, NULL, NULL); if (cli < 0) continue;
        size_t total = 0;
        int got_hdr_end = 0;
        while (total < sizeof(recv_buf) - 1) {
            ssize_t n = recv(cli, recv_buf + total, sizeof(recv_buf) - 1 - total, 0);
            if (n < 0) {
                if (errno == EINTR) continue;
                if (total > 0 && got_hdr_end) break;
                total = 0;
                break;
            }
            if (n == 0) break;
            total += (size_t)n;
            recv_buf[total] = 0;
            for (size_t k = 0; k + 3 < total; k++) {
                if ((unsigned char)recv_buf[k] == 13 &&
                    (unsigned char)recv_buf[k + 1] == 10 &&
                    (unsigned char)recv_buf[k + 2] == 13 &&
                    (unsigned char)recv_buf[k + 3] == 10) {
                    got_hdr_end = 1;
                    break;
                }
            }
            if (got_hdr_end) break;
        }
        if (total == 0) { close(cli); continue; }
        ssize_t n = (ssize_t)total;
        LrcArena arena = {.buf = arena_mem, .cap = app->arena_size, .offset = 0, .alloc_count = 0};
        LrcRequest req; LrcResponse res = {.status = 404};
        if (lrc_parse_request(recv_buf, (size_t)n, &req) == 0) lrc_dispatch(app, &req, &res, &arena);
        else { app->bad_400++; lrc_json(&res, 400, "{\"error\":\"bad_request\"}"); }
        size_t rlen = lrc_build_http_response(&res, resp_buf, sizeof(resp_buf)); if (rlen > 0) send(cli, resp_buf, rlen, 0); close(cli);
    }
}

#ifndef LRC_MAX_BODY_LEN
#define LRC_MAX_BODY_LEN (16u * 1024u * 1024u)
#endif
static size_t lrc_parse_content_length(const char *hdr, size_t hdr_len) {
    if (!hdr || hdr_len == 0) return 0;
    const char *p = hdr;
    const char *end = hdr + hdr_len;
    while (p < end) {
        const char *line_end = memchr(p, '\n', (size_t)(end - p));
        size_t line_len = line_end ? (size_t)(line_end - p) : (size_t)(end - p);
        if (line_len > 15 && strncasecmp(p, "Content-Length:", 15) == 0) {
            const char *v = p + 15;
            while (v < p + line_len && (*v == ' ' || *v == '\t')) v++;
            size_t val = 0;
            int saw_digit = 0;
            while (v < p + line_len && isdigit((unsigned char)*v)) {
                size_t d = (size_t)(*v - '0');
                saw_digit = 1;
                if (val > (SIZE_MAX - d) / 10u) {
                    return LRC_MAX_BODY_LEN;
                }
                val = val * 10u + d;
                v++;
            }
            if (!saw_digit) return 0;
            while (v < p + line_len && (*v == ' ' || *v == '\t' || *v == '\r')) v++;
            if (v != p + line_len) return 0;
            return val > LRC_MAX_BODY_LEN ? LRC_MAX_BODY_LEN : val;
        }
        if (!line_end) break;
        p = line_end + 1;
    }
    return 0;
}

static int lrc_wants_keep_alive(const char *hdr, size_t hdr_len) {
    const char *p = hdr;
    const char *end = hdr + hdr_len;
    while (p < end) {
        const char *line_end = memchr(p, '\n', (size_t)(end - p));
        size_t line_len = line_end ? (size_t)(line_end - p) : (size_t)(end - p);
        if (line_len >= 11 && strncasecmp(p, "Connection:", 11) == 0) {
            char tmp[128];
            size_t n = line_len < sizeof(tmp) - 1 ? line_len : sizeof(tmp) - 1;
            for (size_t i = 0; i < n; i++) tmp[i] = (char)tolower((unsigned char)p[i]);
            tmp[n] = '\0';
            if (strstr(tmp, "close")) return 0;
            if (strstr(tmp, "keep-alive")) return 1;
        }
        if (!line_end) break;
        p = line_end + 1;
    }
    return 0;
}

size_t lrc_expected_body_len(const char *hdr, size_t hdr_len) {
    size_t len = lrc_parse_content_length(hdr, hdr_len);
    return len > 8192u ? 8192u : len;
}

int lrc_should_keep_alive(const char *hdr, size_t hdr_len) {
    return lrc_wants_keep_alive(hdr, hdr_len);
}
