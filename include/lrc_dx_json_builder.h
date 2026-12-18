#ifndef LRC_DX_JSON_BUILDER_H
#define LRC_DX_JSON_BUILDER_H

#include <stddef.h>

typedef struct {
    char *buf;
    size_t cap;
    size_t len;
    int items;
    int overflow;
} LrcDxJsonBuf;

void lrc_dx_jb_init(LrcDxJsonBuf *jb, char *buf, size_t cap);
void lrc_dx_jb_obj_start(LrcDxJsonBuf *jb);
void lrc_dx_jb_obj_end(LrcDxJsonBuf *jb);
void lrc_dx_jb_arr_start(LrcDxJsonBuf *jb);
void lrc_dx_jb_arr_end(LrcDxJsonBuf *jb);
void lrc_dx_jb_kv_str(LrcDxJsonBuf *jb, const char *key, const char *val);
void lrc_dx_jb_kv_long(LrcDxJsonBuf *jb, const char *key, long val);
void lrc_dx_jb_kv_bool(LrcDxJsonBuf *jb, const char *key, int val);

#endif
