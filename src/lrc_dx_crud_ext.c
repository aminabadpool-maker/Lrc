#include "lrc_dx_crud_ext.h"
#include "lrc_dx_validate.h"
#include "lrc_dx_json.h"
#include "lrc_dx_json_obj.h"
#include <stdio.h>
#include <string.h>

int lrc_demo_update_title(LrcDemoStore *store, LrcDxCtx *ctx, int id, const char *new_title) {
    if (!store || !ctx) return -1;
    lrc_dx_mw_cors_and_id(ctx, store->rl.allowed_origin, NULL);
    int mw = lrc_dx_mw_rate_limit(ctx, &store->rl);
    if (mw != 0) return mw;

    const char *tok = NULL;
    if (lrc_dx_require_bearer(ctx, &tok) != 0) {
        return lrc_dx_ctx_json_err(ctx, 401, "unauthorized", "Missing Bearer token");
    }
    if (!lrc_dx_str_non_empty_max(new_title, LRC_DEMO_NAME_LEN - 1)) {
        return lrc_dx_ctx_json_err(ctx, 422, "validation_error", "Invalid title");
    }

    for (int i = 0; i < LRC_DEMO_SLOTS; ++i) {
        if (store->items[i].active && store->items[i].id == id) {
            snprintf(store->items[i].title, sizeof(store->items[i].title), "%s", new_title);
            LrcDxJsonObj obj;
            lrc_dx_jobj_init(&obj, ctx->scratch, sizeof(ctx->scratch));
            lrc_dx_jobj_kv_int(&obj, "id", store->items[i].id);
            lrc_dx_jobj_kv_str(&obj, "title", store->items[i].title);
            return lrc_dx_jobj_finish(&obj, ctx, 200);
        }
    }
    return lrc_dx_ctx_json_err(ctx, 404, "not_found", "Item does not exist");
}

int lrc_demo_search_titles(LrcDemoStore *store, LrcDxCtx *ctx, const char *needle) {
    if (!store || !ctx) return -1;
    lrc_dx_mw_cors_and_id(ctx, store->rl.allowed_origin, NULL);
    int mw = lrc_dx_mw_rate_limit(ctx, &store->rl);
    if (mw != 0) return mw;

    const char *matches[LRC_DEMO_SLOTS];
    size_t count = 0;
    const char *q = needle ? needle : "";
    for (int i = 0; i < LRC_DEMO_SLOTS; ++i) {
        if (store->items[i].active && (q[0] == '\0' || strstr(store->items[i].title, q) != NULL)) {
            matches[count++] = store->items[i].title;
        }
    }
    return lrc_dx_ctx_json_array_str(ctx, 200, "matches", matches, count);
}
