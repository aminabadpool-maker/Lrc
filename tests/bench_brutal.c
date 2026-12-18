#include "lrc.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
static void user_ctrl(const LrcRequest *req, LrcResponse *res, LrcArena *arena) {
    const char *id = lrc_param(req, "id");
    const char *q = lrc_query(req, "q");
    char *body = lrc_arena_printf(arena, "{\"id\":\"%s\",\"q\":\"%s\"}", id ? id : "", q ? q : "");
    if (!body) { lrc_json(res, 507, "{\"error\":\"arena_exhausted\"}"); return; }
    lrc_json(res, 200, body);
}
static int tiny_arena_mw(const LrcRequest *req, LrcResponse *res, LrcArena *arena) {
    (void)req; (void)res;
    if (strcmp(req->path, "/oom") == 0) {
        for (int i = 0; i < 64; i++) {
            if (!lrc_arena_alloc(arena, 512)) { res->status = 507; lrc_json(res, 507, "{\"error\":\"oom\"}"); return 1; }
        }
    }
    return 0;
}
static double now_sec(void) {
    struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
}
int main(void) {
    const int iters = 2000000;
    LrcApp app; lrc_init(&app, 18080);
    lrc_use(&app, tiny_arena_mw);
    lrc_get(&app, "/users/{id}", user_ctrl);
    lrc_get(&app, "/oom", user_ctrl);
    const char *r_ok = "GET /users/ali%20reza?q=c11+arena%21&sort=asc HTTP/1.1\r\nHost: x\r\nUser-Agent: brutal/1\r\n\r\n";
    const char *r_405 = "DELETE /users/99 HTTP/1.1\r\nHost: x\r\n\r\n";
    const char *r_404 = "GET /nope/123 HTTP/1.1\r\nHost: x\r\n\r\n";
    const char *r_oom = "GET /oom HTTP/1.1\r\nHost: x\r\n\r\n";
    const char *r_bad = "BROKEN_REQUEST\r\n\r\n";
    uint8_t *mem = malloc(16384); char out[4096];
    uint64_t c200 = 0, c400 = 0, c404 = 0, c405 = 0, c507 = 0;
    double t0 = now_sec();
    for (int i = 0; i < iters; i++) {
        LrcArena a = {.buf = mem, .cap = 16384, .offset = 0, .alloc_count = 0};
        LrcRequest req; LrcResponse res = {.status = 404};
        int mode = i % 1000;
        const char *raw = (mode == 999) ? r_bad : (mode >= 990) ? r_oom : (mode >= 950) ? r_404 : (mode >= 900) ? r_405 : r_ok;
        int exp = (mode == 999) ? 400 : (mode >= 990) ? 507 : (mode >= 950) ? 404 : (mode >= 900) ? 405 : 200;
        int st;
        if (lrc_parse_request(raw, strlen(raw), &req) != 0) { st = 400; lrc_json(&res, 400, "{\"error\":\"bad\"}"); }
        else { st = lrc_dispatch(&app, &req, &res, &a); }
        if (st != exp) { fprintf(stderr, "mismatch i=%d got=%d exp=%d\n", i, st, exp); free(mem); lrc_free(&app); return 1; }
        if (lrc_build_http_response(&res, out, sizeof(out)) == 0) { fprintf(stderr, "build fail\n"); free(mem); lrc_free(&app); return 1; }
        if (st == 200) c200++; else if (st == 400) c400++; else if (st == 404) c404++; else if (st == 405) c405++; else if (st == 507) c507++;
    }
    double dt = now_sec() - t0;
    printf("BRUTAL_PIPE iters=%d dt=%.3fs rps=%.0f 200=%llu 405=%llu 404=%llu 507=%llu 400=%llu\n",
           iters, dt, dt > 0 ? iters / dt : 0,
           (unsigned long long)c200, (unsigned long long)c405, (unsigned long long)c404,
           (unsigned long long)c507, (unsigned long long)c400);
    free(mem); lrc_free(&app); return 0;
}
