#define _POSIX_C_SOURCE 200809L
#include "lrc.h"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

static void *arena_alloc(LrcArena *a, size_t n) {
    size_t aligned = (n + 7u) & ~7u;
    if (a->offset + aligned > a->cap) return NULL;
    void *p = a->buf + a->offset;
    a->offset += aligned;
    return p;
}

void lrc_init(LrcApp *app, uint16_t port) {
    memset(app, 0, sizeof(*app));
    app->port = port;
    app->cap = 32;
    app->routes = calloc(app->cap, sizeof(LrcRoute));
}

void lrc_free(LrcApp *app) {
    free(app->routes);
    app->routes = NULL;
    app->count = app->cap = 0;
}

static void lrc_add_route(LrcApp *app, const char *method, const char *pattern, LrcHandler handler) {
    if (!app->routes || app->count == app->cap) {
        size_t new_cap = app->cap ? app->cap * 2 : 32;
        LrcRoute *next = realloc(app->routes, new_cap * sizeof(LrcRoute));
        if (!next) return;
        app->routes = next;
        app->cap = new_cap;
    }
    LrcRoute *r = &app->routes[app->count++];
    snprintf(r->method, sizeof(r->method), "%s", method);
    snprintf(r->pattern, sizeof(r->pattern), "%s", pattern);
    r->handler = handler;
}

void lrc_get(LrcApp *app, const char *pattern, LrcHandler handler) {
    lrc_add_route(app, "GET", pattern, handler);
}

void lrc_post(LrcApp *app, const char *pattern, LrcHandler handler) {
    lrc_add_route(app, "POST", pattern, handler);
}

static LrcHandler match_route(const LrcApp *app, const char *method, const char *path) {
    for (size_t i = 0; i < app->count; i++) {
        if (strcmp(app->routes[i].method, method) == 0 &&
            strcmp(app->routes[i].pattern, path) == 0) {
            return app->routes[i].handler;
        }
    }
    return NULL;
}

static int parse_request_line(const char *raw, LrcRequest *req) {
    const char *sp1 = strchr(raw, ' ');
    if (!sp1) return -1;
    size_t mlen = (size_t)(sp1 - raw);
    if (mlen == 0 || mlen >= sizeof(req->method)) return -1;
    memcpy(req->method, raw, mlen);
    req->method[mlen] = '\0';

    const char *p = sp1 + 1;
    const char *sp2 = strchr(p, ' ');
    if (!sp2) return -1;
    size_t plen = (size_t)(sp2 - p);
    if (plen == 0 || plen >= sizeof(req->path)) return -1;
    memcpy(req->path, p, plen);
    req->path[plen] = '\0';

    char *q = strchr(req->path, '?');
    if (q) *q = '\0';
    return 0;
}

int lrc_listen(LrcApp *app) {
    int srv = socket(AF_INET, SOCK_STREAM, 0);
    if (srv < 0) return -1;

    int opt = 1;
    setsockopt(srv, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    struct sockaddr_in addr = {0};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons(app->port);

    if (bind(srv, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        close(srv);
        return -1;
    }
    if (listen(srv, 128) < 0) {
        close(srv);
        return -1;
    }

    printf("Lrc listening on http://0.0.0.0:%u\n", app->port);

    uint8_t arena_mem[16384];
    char recv_buf[4096];

    for (;;) {
        int cli = accept(srv, NULL, NULL);
        if (cli < 0) continue;

        ssize_t n = recv(cli, recv_buf, sizeof(recv_buf) - 1, 0);
        if (n <= 0) {
            close(cli);
            continue;
        }
        recv_buf[n] = '\0';

        LrcArena arena = {.buf = arena_mem, .cap = sizeof(arena_mem), .offset = 0};
        LrcRequest req = {0};
        LrcResponse res = {.status = 404, .content_type = "application/json", .body = "{\"error\":\"not_found\"}"};

        if (parse_request_line(recv_buf, &req) == 0) {
            LrcHandler h = match_route(app, req.method, req.path);
            if (h) {
                res.status = 200;
                h(&req, &res, &arena);
            }
        }

        const char *status_text = (res.status == 200) ? "OK" : "Not Found";
        char header[512];
        int hlen = snprintf(
            header, sizeof(header),
            "HTTP/1.1 %d %s\r\n"
            "Content-Type: %s\r\n"
            "Content-Length: %zu\r\n"
            "Connection: close\r\n\r\n",
            res.status, status_text, res.content_type, strlen(res.body)
        );

        send(cli, header, (size_t)hlen, 0);
        send(cli, res.body, strlen(res.body), 0);
        close(cli);
    }
}

static void home_ctrl(const LrcRequest *req, LrcResponse *res, LrcArena *arena) {
    (void)req;
    char *json = arena_alloc(arena, 128);
    snprintf(json, 128, "{\"framework\":\"Lrc\",\"lang\":\"C11\",\"status\":\"alive\"}");
    res->body = json;
}

static void ping_ctrl(const LrcRequest *req, LrcResponse *res, LrcArena *arena) {
    (void)req;
    (void)arena;
    res->content_type = "text/plain";
    res->body = "pong";
}

int main(void) {
    LrcApp app;
    lrc_init(&app, 8080);

    lrc_get(&app, "/", home_ctrl);
    lrc_get(&app, "/ping", ping_ctrl);

    int rc = lrc_listen(&app);
    lrc_free(&app);
    return rc;
}
