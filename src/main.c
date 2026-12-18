#include "lrc.h"
#include <stdio.h>

static void home_ctrl(const LrcRequest *req, LrcResponse *res, LrcArena *arena) {
    (void)req;
    const char *body = lrc_arena_printf(arena, "{\"framework\":\"Lrc\",\"version\":\"0.2\",\"status\":\"alive\"}");
    if (!body) {
        lrc_json(res, 507, "{\"error\":\"arena_exhausted\"}");
        return;
    }
    lrc_json(res, 200, body);
}

static void user_ctrl(const LrcRequest *req, LrcResponse *res, LrcArena *arena) {
    const char *id = lrc_param(req, "id");
    const char *tab = lrc_query(req, "tab");
    const char *body = lrc_arena_printf(
        arena,
        "{\"user_id\":\"%s\",\"tab\":\"%s\"}",
        id ? id : "unknown",
        tab ? tab : "default"
    );
    if (!body) {
        lrc_json(res, 507, "{\"error\":\"arena_exhausted\"}");
        return;
    }
    lrc_json(res, 200, body);
}

static void ping_ctrl(const LrcRequest *req, LrcResponse *res, LrcArena *arena) {
    (void)req;
    (void)arena;
    lrc_json(res, 200, "{\"pong\":true}");
}

static int cors_mw(const LrcRequest *req, LrcResponse *res, LrcArena *arena) {
    (void)req;
    (void)arena;
    snprintf(res->extra_headers, sizeof(res->extra_headers), "Access-Control-Allow-Origin: *\r\n");
    return 0;
}

#include <stdlib.h>

static int lrc_resolve_port(int argc, char **argv) {
    if (argc > 1 && argv[1] && argv[1][0] != '\0') {
        int p = atoi(argv[1]);
        if (p > 0 && p < 65536) return p;
    }
    const char *env = getenv("LRC_PORT");
    if (env && env[0] != '\0') {
        int p = atoi(env);
        if (p > 0 && p < 65536) return p;
    }
    return 8080;
}

int main(int argc, char **argv) {
    LrcApp app;
    int port = lrc_resolve_port(argc, argv);
    lrc_init(&app, port);
    lrc_use(&app, cors_mw);
    lrc_get(&app, "/", home_ctrl);
    lrc_get(&app, "/ping", ping_ctrl);
    lrc_get(&app, "/users/{id}", user_ctrl);
    int rc = lrc_listen(&app);
    lrc_free(&app);
    return rc;
}
