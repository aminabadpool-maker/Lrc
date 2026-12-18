#ifndef LRC_H
#define LRC_H

#include <stddef.h>
#include <stdint.h>

typedef struct {
    uint8_t *buf;
    size_t cap;
    size_t offset;
} LrcArena;

typedef struct {
    char method[16];
    char path[256];
} LrcRequest;

typedef struct {
    int status;
    const char *content_type;
    const char *body;
} LrcResponse;

typedef void (*LrcHandler)(const LrcRequest *req, LrcResponse *res, LrcArena *arena);

typedef struct {
    char method[16];
    char pattern[256];
    LrcHandler handler;
} LrcRoute;

typedef struct {
    LrcRoute *routes;
    size_t count;
    size_t cap;
    uint16_t port;
} LrcApp;

void lrc_init(LrcApp *app, uint16_t port);
void lrc_free(LrcApp *app);
void lrc_get(LrcApp *app, const char *pattern, LrcHandler handler);
void lrc_post(LrcApp *app, const char *pattern, LrcHandler handler);
int  lrc_listen(LrcApp *app);

#endif
