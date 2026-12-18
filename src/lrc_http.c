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
int lrc_parse_request(const char *raw, size_t raw_len, LrcRequest *req) {
    if (!raw || raw_len == 0 || !req) return -1; memset(req, 0, sizeof(*req));
    const char *le = strstr(raw, "\r\n"); if (!le || le >= raw + raw_len) return -1;
    const char *s1 = memchr(raw, ' ', (size_t)(le - raw)); if (!s1) return -1;
    size_t ml = (size_t)(s1 - raw); if (ml == 0 || ml >= sizeof(req->method)) return -1; memcpy(req->method, raw, ml);
    const char *s2 = memchr(s1 + 1, ' ', (size_t)(le - (s1 + 1))); if (!s2) return -1;
    size_t ul = (size_t)(s2 - (s1 + 1)); if (ul == 0) return -1;
    char uri[512]; if (ul >= sizeof(uri)) ul = sizeof(uri) - 1; memcpy(uri, s1 + 1, ul); uri[ul] = '\0';
    char *q = strchr(uri, '?'); if (q) { *q = '\0'; snprintf(req->query_raw, sizeof(req->query_raw), "%s", q + 1); parse_query(req->query_raw, req->query, LRC_MAX_QUERY, &req->query_count); }
    lrc_url_decode(uri, strlen(uri), req->path, sizeof(req->path));
    size_t vl = (size_t)(le - (s2 + 1)); if (vl >= sizeof(req->version)) vl = sizeof(req->version) - 1; memcpy(req->version, s2 + 1, vl);
    const char *cur = le + 2;
    while (cur < raw + raw_len) {
        const char *eol = strstr(cur, "\r\n"); if (!eol || eol > raw + raw_len) break; if (eol == cur) { cur = eol + 2; break; }
        const char *col = memchr(cur, ':', (size_t)(eol - cur));
        if (col && req->header_count < LRC_MAX_HEADERS) {
            size_t kl = (size_t)(col - cur); const char *v = col + 1; while (v < eol && (*v == ' ' || *v == '\t')) v++; size_t vlen = (size_t)(eol - v);
            if (kl < sizeof(req->headers[0].key) && vlen < sizeof(req->headers[0].val)) { LrcKV *h = &req->headers[req->header_count++]; memcpy(h->key, cur, kl); memcpy(h->val, v, vlen); }
        }
        cur = eol + 2;
    }
    if (cur < raw + raw_len) { req->body = cur; req->body_len = (size_t)((raw + raw_len) - cur); }
    return 0;
}
size_t lrc_build_http_response(const LrcResponse *res, char *out, size_t out_cap) {
    const char *st = (res->status == 200) ? "OK" : (res->status == 400) ? "Bad Request" : (res->status == 404) ? "Not Found" : (res->status == 405) ? "Method Not Allowed" : "Error";
    const char *ct = res->content_type[0] ? res->content_type : "application/json";
    int n = snprintf(out, out_cap, "HTTP/1.1 %d %s\r\nContent-Type: %s\r\nContent-Length: %zu\r\n%sConnection: close\r\n\r\n", res->status, st, ct, res->body_len, res->extra_headers);
    if (n < 0 || (size_t)n >= out_cap) return 0; size_t hlen = (size_t)n;
    if (res->body && res->body_len > 0 && hlen + res->body_len < out_cap) { memcpy(out + hlen, res->body, res->body_len); hlen += res->body_len; out[hlen] = '\0'; }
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
            if (memmem(p, line_len, "close", 5)) return 0;
            if (memmem(p, line_len, "keep-alive", 10)) return 1;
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
