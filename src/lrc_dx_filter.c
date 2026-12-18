#include "lrc_dx_filter.h"
#include "lrc_dx_json_obj.h"
#include <stdio.h>
#include <string.h>

static int cmp_idx(const LrcDemoStore *store, int a, int b, LrcDxSortMode mode) {
    const LrcDemoItem *ia = &store->items[a];
    const LrcDemoItem *ib = &store->items[b];
    if (mode == LRC_SORT_ID_DESC) return (ib->id > ia->id) - (ib->id < ia->id);
    if (mode == LRC_SORT_TITLE_ASC) return strcmp(ia->title, ib->title);
    if (mode == LRC_SORT_TITLE_DESC) return strcmp(ib->title, ia->title);
    return (ia->id > ib->id) - (ia->id < ib->id);
}

int lrc_demo_filter_query(const LrcDemoStore *store, const LrcDxFilterSpec *spec,
                          int *out_ids, size_t cap, size_t *out_count, LrcDxPageMeta *out_meta) {
    if (!store || !spec || !out_ids || cap == 0) return LRC_DX_ERR_ARG;

    int matched_idx[LRC_DEMO_SLOTS];
    size_t matched_n = 0;

    for (int i = 0; i < LRC_DEMO_SLOTS; ++i) {
        const LrcDemoItem *it = &store->items[i];
        if (spec->active_only && !it->active) continue;
        if (spec->contains[0] != '\0' && strstr(it->title, spec->contains) == NULL) continue;
        if (matched_n < LRC_DEMO_SLOTS) matched_idx[matched_n++] = i;
    }

    for (size_t i = 0; i < matched_n; ++i) {
        for (size_t j = i + 1; j < matched_n; ++j) {
            if (cmp_idx(store, matched_idx[i], matched_idx[j], spec->sort) > 0) {
                int tmp = matched_idx[i];
                matched_idx[i] = matched_idx[j];
                matched_idx[j] = tmp;
            }
        }
    }

    LrcDxPageMeta meta = lrc_dx_page_meta_calc(spec->page, spec->per_page, (int)matched_n);
    size_t start = (size_t)(meta.page - 1) * (size_t)meta.per_page;
    size_t written = 0;
    for (size_t k = start; k < matched_n && written < (size_t)meta.per_page && written < cap; ++k) {
        out_ids[written++] = store->items[matched_idx[k]].id;
    }

    if (out_count) *out_count = written;
    if (out_meta) *out_meta = meta;
    return LRC_DX_OK;
}

int lrc_demo_index_filtered(const LrcDemoStore *store, LrcDxCtx *ctx, const LrcDxFilterSpec *spec) {
    if (!store || !ctx || !spec) return LRC_DX_ERR_ARG;
    int ids[64];
    size_t count = 0;
    LrcDxPageMeta meta;
    int rc = lrc_demo_filter_query(store, spec, ids, 64, &count, &meta);
    if (rc != LRC_DX_OK) return lrc_dx_ctx_json_err(ctx, 400, "bad_filter", "Invalid filter parameters");

    char list_buf[256];
    size_t pos = 0;
    list_buf[pos++] = '[';
    for (size_t i = 0; i < count && pos + 20 < sizeof(list_buf); ++i) {
        if (i > 0) list_buf[pos++] = ',';
        pos += (size_t)snprintf(list_buf + pos, sizeof(list_buf) - pos, "%d", ids[i]);
    }
    list_buf[pos++] = ']';
    list_buf[pos] = '\0';

    return lrc_dx_ctx_json_paged_ok(ctx, 200, "ids", list_buf, meta);
}
