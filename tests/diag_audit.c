#include "lrc.h"
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static int g_fail = 0;
#define CHECK(cond, msg) do { if (!(cond)) { fprintf(stderr, "[FAIL] %s\n", (msg)); g_fail++; } else { printf("[PASS] %s\n", (msg)); } } while (0)
static void dummy_ctrl(const LrcRequest *req, LrcResponse *res, LrcArena *arena) {
    (void)req; (void)arena; lrc_json(res, 200, "{\"ok\":1}");
}
int main(void) {
    uint8_t mem[128];
    LrcArena a = {.buf = mem, .cap = sizeof(mem), .offset = 0, .alloc_count = 0};
    CHECK(lrc_arena_alloc(&a, 0) == NULL, "arena zero alloc returns NULL");
    CHECK(lrc_arena_alloc(&a, SIZE_MAX - 2) == NULL, "arena alignment wrap-around guarded");
    CHECK(lrc_arena_alloc(&a, 128) != NULL, "arena exact capacity alloc");
    CHECK(lrc_arena_alloc(&a, 8) == NULL, "arena exhaustion returns NULL");
    char dec[32];
    lrc_url_decode("a%2", 3, dec, sizeof(dec));
    CHECK(strcmp(dec, "a%2") == 0, "truncated percent escape preserved");
    lrc_url_decode("x%ZZy+z", 8, dec, sizeof(dec));
    CHECK(strcmp(dec, "x%ZZy z") == 0, "invalid hex + plus handled");
    LrcKV params[4]; size_t pc = 0;
    CHECK(lrc_match_pattern("/users/{id}", "/users/42", params, &pc) == 1 && pc == 1, "valid param route");
    CHECK(lrc_match_pattern("/users/{id", "/users/42", params, &pc) == 0, "unclosed brace rejected");
    CHECK(lrc_match_pattern("/users/{id}", "/users/", params, &pc) == 0, "empty param segment rejected");
    CHECK(lrc_match_pattern("/users/{id}", "/users/../secret", params, &pc) == 0, "dot-dot segment rejected");
    LrcRequest req;
    CHECK(lrc_parse_request("GET /a HTTP/1.1\nHost: x\n\n", 24, &req) == -1, "LF-only request rejected");
    const char *qreq = "GET /items?flag&empty=&enc=a%20b HTTP/1.1\r\nHost: x\r\n\r\n";
    CHECK(lrc_parse_request(qreq, strlen(qreq), &req) == 0 && req.query_count == 3, "query edge cases parsed");
    LrcResponse res = {0}; lrc_json(&res, 200, "{\"hello\":\"world\"}");
    char tiny[32];
    CHECK(lrc_build_http_response(&res, tiny, sizeof(tiny)) == 0, "tiny response buffer fails safely");
    LrcApp app; lrc_init(&app, 8080); lrc_get(&app, "/users/{id}", dummy_ctrl);
    memset(&req, 0, sizeof(req)); snprintf(req.method, sizeof(req.method), "GET"); snprintf(req.path, sizeof(req.path), "/users/9");
    res.status = 404;
    CHECK(lrc_dispatch(&app, &req, &res, &a) == 200, "dispatch 200");
    lrc_free(&app);
    printf("SUMMARY failures=%d\\n", g_fail);
    return g_fail ? 1 : 0;
}
