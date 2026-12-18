#include "lrc.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
static void user_ctrl(const LrcRequest *req, LrcResponse *res, LrcArena *arena) { const char *id = lrc_param(req, "id"); lrc_json(res, 200, lrc_arena_printf(arena, "{\"ok\":true,\"id\":\"%s\"}", id ? id : "none")); }
static double now_sec(void) { struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts); return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9; }
int main(void) {
    const int iters = 100000; LrcApp app; lrc_init(&app, 8080); lrc_get(&app, "/users/{id}", user_ctrl);
    const char *ok = "GET /users/42?tab=posts HTTP/1.1\r\nHost: localhost:8080\r\n\r\n";
    const char *m405 = "POST /users/42 HTTP/1.1\r\nHost: localhost:8080\r\n\r\n";
    uint8_t *mem = malloc(16384); char out[4096]; double t0 = now_sec();
    for (int i = 0; i < iters; i++) {
        LrcArena a = {.buf = mem, .cap = 16384, .offset = 0, .alloc_count = 0}; LrcRequest req; LrcResponse res = {.status = 404};
        const char *raw = (i % 100 == 99) ? m405 : ok;
        if (lrc_parse_request(raw, strlen(raw), &req) != 0) return 1;
        int st = lrc_dispatch(&app, &req, &res, &a);
        if (st != ((i % 100 == 99) ? 405 : 200)) return 1;
        if (lrc_build_http_response(&res, out, sizeof(out)) == 0) return 1;
    }
    double dt = now_sec() - t0;
    printf("iters=%d elapsed=%.3fs rps=%.0f 200=%llu 405=%llu\n", iters, dt, dt > 0 ? iters / dt : 0, (unsigned long long)app.ok_200, (unsigned long long)app.method_405);
    free(mem); lrc_free(&app); return 0;
}
