#ifndef LRC_H
#define LRC_H
#include <stddef.h>
#include <stdint.h>
#define LRC_MAX_PARAMS 16
#define LRC_MAX_HEADERS 32
#define LRC_MAX_QUERY 32
#define LRC_MAX_MIDDLEWARES 16
typedef struct { uint8_t *buf; size_t cap; size_t offset; size_t alloc_count; } LrcArena;
typedef struct { char key[64]; char val[192]; } LrcKV;
typedef struct {
    char method[16]; char path[256]; char query_raw[256]; char version[16];
    const char *body; size_t body_len;
    LrcKV params[LRC_MAX_PARAMS]; size_t param_count;
    LrcKV headers[LRC_MAX_HEADERS]; size_t header_count;
    LrcKV query[LRC_MAX_QUERY]; size_t query_count;
} LrcRequest;
typedef struct { int status; char content_type[64]; char extra_headers[512]; const char *body; size_t body_len; } LrcResponse;
typedef void (*LrcHandler)(const LrcRequest *req, LrcResponse *res, LrcArena *arena);
typedef int (*LrcMiddleware)(const LrcRequest *req, LrcResponse *res, LrcArena *arena);
typedef struct { char method[16]; char pattern[256]; LrcHandler handler; } LrcRoute;
typedef struct {
    LrcRoute *routes; size_t count; size_t cap;
    LrcMiddleware middlewares[LRC_MAX_MIDDLEWARES]; size_t mw_count;
    uint16_t port; int backlog; size_t arena_size;
    uint64_t total_requests; uint64_t ok_200; uint64_t bad_400; uint64_t not_found_404; uint64_t method_405;
} LrcApp;
void *lrc_arena_alloc(LrcArena *a, size_t n);
char *lrc_arena_printf(LrcArena *a, const char *fmt, ...);
void lrc_init(LrcApp *app, uint16_t port);
void lrc_free(LrcApp *app);
void lrc_use(LrcApp *app, LrcMiddleware mw);
void lrc_get(LrcApp *app, const char *pattern, LrcHandler handler);
void lrc_post(LrcApp *app, const char *pattern, LrcHandler handler);
void lrc_put(LrcApp *app, const char *pattern, LrcHandler handler);
void lrc_delete(LrcApp *app, const char *pattern, LrcHandler handler);
int lrc_match_pattern(const char *pattern, const char *path, LrcKV *params, size_t *pcount);
int lrc_dispatch(LrcApp *app, const LrcRequest *req, LrcResponse *res, LrcArena *arena);
const char *lrc_param(const LrcRequest *req, const char *key);
const char *lrc_header(const LrcRequest *req, const char *key);
const char *lrc_query(const LrcRequest *req, const char *key);
void lrc_json(LrcResponse *res, int status, const char *json_body);
void lrc_text(LrcResponse *res, int status, const char *text_body);
void lrc_url_decode(const char *src, size_t len, char *dst, size_t dst_cap);
int lrc_parse_request(const char *raw, size_t raw_len, LrcRequest *req);
size_t lrc_build_http_response(const LrcResponse *res, char *out, size_t out_cap);
int lrc_listen(LrcApp *app);

/* HTTP framing helpers */
size_t lrc_expected_body_len(const char *hdr, size_t hdr_len);
int lrc_should_keep_alive(const char *hdr, size_t hdr_len);
#endif
