#ifndef LRC_DX_FILTER_H
#define LRC_DX_FILTER_H

#include <stddef.h>
#include "lrc_dx_crud_demo.h"
#include "lrc_dx_query_ex.h"
#include "lrc_dx_status.h"

typedef enum {
    LRC_SORT_ID_ASC = 0,
    LRC_SORT_ID_DESC = 1,
    LRC_SORT_TITLE_ASC = 2,
    LRC_SORT_TITLE_DESC = 3
} LrcDxSortMode;

typedef struct {
    char contains[64];
    int active_only;
    LrcDxSortMode sort;
    int page;
    int per_page;
} LrcDxFilterSpec;

int lrc_demo_filter_query(const LrcDemoStore *store, const LrcDxFilterSpec *spec,
                          int *out_ids, size_t cap, size_t *out_count, LrcDxPageMeta *out_meta);
int lrc_demo_index_filtered(const LrcDemoStore *store, LrcDxCtx *ctx, const LrcDxFilterSpec *spec);

#endif
