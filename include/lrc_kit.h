#ifndef LRC_KIT_H
#define LRC_KIT_H

#include "lrc.h"

#define LRC_REQ_GUARD(req, res) do { \
    if (!(req) || !(res)) return; \
} while (0)

#define LRC_MW_GUARD(req, res) do { \
    if (!(req) || !(res)) return 400; \
} while (0)

#define LRC_JSON_ERR(res, status, code_lit) do { \
    lrc_json((res), (status), "{\"error\":\"" code_lit "\"}"); \
} while (0)

static inline const char *lrc_param_or(const LrcRequest *req, const char *key, const char *fallback) {
    if (!req || !key) return fallback;
    const char *v = lrc_param(req, key);
    return (v && v[0] != '\0') ? v : fallback;
}

#endif
