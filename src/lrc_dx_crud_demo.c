#include "lrc_dx_crud_demo.h"
#include "lrc_dx_validate.h"
#include "lrc_dx_json.h"
#include <stdio.h>
#include <string.h>

void lrc_demo_store_init(LrcDemoStore *store, int rate_limit) {
    if (!store) return;
    memset(store, 0, sizeof(*store));
    store->next_id = 1;
    lrc_dx_rl_init(&store->rl, rate_limit > 0 ? rate_limit : 1000, "*");
}

int lrc_demo_index(LrcDemoStore *store, LrcDxCtx *ctx) {
    if (!store || !ctx) return -1;
    lrc_dx_mw_cors_and_id(ctx, store->rl.allowed_origin, NULL);
    int mw = lrc_dx_mw_rate_limit(ctx, &store->rl);
    if (mw != 0) return mw;

    int page = 1, per_page = 10;
    lrc_dx_query_range_int(ctx, "page", 1, 100, 1, &page);
    lrc_dx_query_range_int(ctx, "per_page", 1, 32, 10, &per_page);

    const char *titles[LRC_DEMO_SLOTS];
    size_t count = 0;
    for (int i = 0; i < LRC_DEMO_SLOTS && count < (size_t)per_page; ++i) {
        if (store->items[i].active) {
            titles[count++] = store->items[i].title;
        }
    }
    return lrc_dx_ctx_json_array_str(ctx, 200, "items", titles, count);
}

int lrc_demo_show(LrcDemoStore *store, LrcDxCtx *ctx, int id) {
    if (!store || !ctx) return -1;
    lrc_dx_mw_cors_and_id(ctx, store->rl.allowed_origin, NULL);
    int mw = lrc_dx_mw_rate_limit(ctx, &store->rl);
    if (mw != 0) return mw;

    for (int i = 0; i < LRC_DEMO_SLOTS; ++i) {
        if (store->items[i].active && store->items[i].id == id) {
            return lrc_dx_ctx_json_meta_item(ctx, 200, "title", store->items[i].title, 1, 1);
        }
    }
    return lrc_dx_ctx_json_err(ctx, 404, "not_found", "Item does not exist");
}

int lrc_demo_store_create(LrcDemoStore *store, LrcDxCtx *ctx, const char *title) {
    if (!store || !ctx) return -1;
    lrc_dx_mw_cors_and_id(ctx, store->rl.allowed_origin, NULL);
    int mw = lrc_dx_mw_rate_limit(ctx, &store->rl);
    if (mw != 0) return mw;

    const char *tok = NULL;
    if (lrc_dx_require_bearer(ctx, &tok) != 0) {
        return lrc_dx_ctx_json_err(ctx, 401, "unauthorized", "Missing Bearer token");
    }
    if (!lrc_dx_str_non_empty_max(title, LRC_DEMO_NAME_LEN - 1)) {
        return lrc_dx_ctx_json_err(ctx, 422, "validation_error", "Invalid title");
    }

    for (int i = 0; i < LRC_DEMO_SLOTS; ++i) {
        if (!store->items[i].active) {
            store->items[i].active = 1;
            store->items[i].id = store->next_id++;
            snprintf(store->items[i].title, sizeof(store->items[i].title), "%s", title);
            return lrc_dx_ctx_json_meta_item(ctx, 201, "title", store->items[i].title, 1, 1);
        }
    }
    return lrc_dx_ctx_json_err(ctx, 507, "store_full", "No free slot");
}

int lrc_demo_destroy(LrcDemoStore *store, LrcDxCtx *ctx, int id) {
    if (!store || !ctx) return -1;
    lrc_dx_mw_cors_and_id(ctx, store->rl.allowed_origin, NULL);
    int mw = lrc_dx_mw_rate_limit(ctx, &store->rl);
    if (mw != 0) return mw;

    for (int i = 0; i < LRC_DEMO_SLOTS; ++i) {
        if (store->items[i].active && store->items[i].id == id) {
            store->items[i].active = 0;
            return lrc_dx_ctx_json_ok(ctx, 200, "deleted", "true");
        }
    }
    return lrc_dx_ctx_json_err(ctx, 404, "not_found", "Item does not exist");
}
