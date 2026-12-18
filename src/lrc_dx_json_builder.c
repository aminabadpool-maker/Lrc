#include "lrc_dx_json_builder.h"
#include <stdio.h>
#include <string.h>

static void jb_raw(LrcDxJsonBuf *jb, const char *s) {
    if (!jb || !jb->buf || jb->cap == 0 || jb->overflow || !s) return;
    size_t n = strlen(s);
    if (jb->len + n + 1 > jb->cap) {
        jb->overflow = 1;
        return;
    }
    memcpy(jb->buf + jb->len, s, n);
    jb->len += n;
    jb->buf[jb->len] = '\0';
}

static void jb_escaped_str(LrcDxJsonBuf *jb, const char *s) {
    jb_raw(jb, "\"");
    if (!s) s = "";
    for (const unsigned char *p = (const unsigned char *)s; *p; ++p) {
        if (*p == '"' || *p == '\\') {
            char esc[3] = { '\\', (char)*p, '\0' };
            jb_raw(jb, esc);
        } else if (*p == '\n') {
            jb_raw(jb, "\\n");
        } else if (*p == '\r') {
            jb_raw(jb, "\\r");
        } else if (*p >= 0x20) {
            char ch[2] = { (char)*p, '\0' };
            jb_raw(jb, ch);
        }
    }
    jb_raw(jb, "\"");
}

static void jb_sep_if_needed(LrcDxJsonBuf *jb) {
    if (jb->items > 0) jb_raw(jb, ",");
    jb->items += 1;
}

void lrc_dx_jb_init(LrcDxJsonBuf *jb, char *buf, size_t cap) {
    if (!jb) return;
    jb->buf = buf;
    jb->cap = cap;
    jb->len = 0;
    jb->items = 0;
    jb->overflow = 0;
    if (buf && cap > 0) buf[0] = '\0';
}

void lrc_dx_jb_obj_start(LrcDxJsonBuf *jb) { jb_raw(jb, "{"); jb->items = 0; }
void lrc_dx_jb_obj_end(LrcDxJsonBuf *jb)   { jb_raw(jb, "}"); jb->items = 1; }
void lrc_dx_jb_arr_start(LrcDxJsonBuf *jb) { jb_raw(jb, "["); jb->items = 0; }
void lrc_dx_jb_arr_end(LrcDxJsonBuf *jb)   { jb_raw(jb, "]"); jb->items = 1; }

void lrc_dx_jb_kv_str(LrcDxJsonBuf *jb, const char *key, const char *val) {
    if (!jb || jb->overflow) return;
    jb_sep_if_needed(jb);
    jb_escaped_str(jb, key);
    jb_raw(jb, ":");
    jb_escaped_str(jb, val);
}

void lrc_dx_jb_kv_long(LrcDxJsonBuf *jb, const char *key, long val) {
    if (!jb || jb->overflow) return;
    jb_sep_if_needed(jb);
    jb_escaped_str(jb, key);
    char num[48];
    snprintf(num, sizeof(num), ":%ld", val);
    jb_raw(jb, num);
}

void lrc_dx_jb_kv_bool(LrcDxJsonBuf *jb, const char *key, int val) {
    if (!jb || jb->overflow) return;
    jb_sep_if_needed(jb);
    jb_escaped_str(jb, key);
    jb_raw(jb, val ? ":true" : ":false");
}
