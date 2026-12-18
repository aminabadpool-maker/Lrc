#ifndef LRC_DX_H
#define LRC_DX_H

#include <stddef.h>
#include <stdint.h>
#include "lrc.h"
#include "lrc_kit.h"

typedef struct {
    char *data;
    size_t cap;
    size_t len;
    int overflow;
} LrcDxBuf;

typedef int (*LrcDxMwFn)(const LrcRequest *req, LrcResponse *res, LrcArena *arena, void *ctx);
typedef void (*LrcDxHandlerFn)(const LrcRequest *req, LrcResponse *res, LrcArena *arena, void *ctx);

typedef struct {
    const LrcDxMwFn *mws;
    size_t mw_count;
    LrcDxHandlerFn handler;
    void *ctx;
} LrcDxPipeline;

void lrc_dx_buf_init(LrcDxBuf *b, char *storage, size_t cap);
int  lrc_dx_buf_append(LrcDxBuf *b, const char *s, size_t len);
int  lrc_dx_buf_append_cstr(LrcDxBuf *b, const char *s);
int  lrc_dx_buf_append_json_str(LrcDxBuf *b, const char *s);

const char *lrc_dx_query_get(const char *query, const char *key, char *out, size_t out_cap);
int         lrc_dx_query_int(const char *query, const char *key, int fallback, int *out_val);

void lrc_dx_reply_err(LrcResponse *res, int status, const char *code, const char *msg);
void lrc_dx_reply_json_kv_str(LrcResponse *res, int status, const char *k, const char *v);
int  lrc_dx_run_pipeline(const LrcDxPipeline *p, const LrcRequest *req, LrcResponse *res, LrcArena *arena);

#endif
