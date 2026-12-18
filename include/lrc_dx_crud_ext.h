#ifndef LRC_DX_CRUD_EXT_H
#define LRC_DX_CRUD_EXT_H

#include "lrc_dx_crud_demo.h"

int lrc_demo_update_title(LrcDemoStore *store, LrcDxCtx *ctx, int id, const char *new_title);
int lrc_demo_search_titles(LrcDemoStore *store, LrcDxCtx *ctx, const char *needle);

#endif
