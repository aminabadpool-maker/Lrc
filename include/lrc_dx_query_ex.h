#ifndef LRC_DX_QUERY_EX_H
#define LRC_DX_QUERY_EX_H

#include <stddef.h>
#include "lrc_dx_ctx.h"

typedef struct {
    int page;
    int per_page;
    int total;
    int total_pages;
} LrcDxPageMeta;

size_t lrc_dx_url_decode_copy(const char *src, char *dst, size_t dst_cap);
int lrc_dx_query_get_str(const char *query, const char *key, char *out, size_t out_cap);
LrcDxPageMeta lrc_dx_page_meta_calc(int page, int per_page, int total);
int lrc_dx_ctx_json_paged_ok(LrcDxCtx *ctx, int status, const char *key, const char *val, LrcDxPageMeta meta);

#endif
