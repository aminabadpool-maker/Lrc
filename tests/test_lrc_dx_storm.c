#define _POSIX_C_SOURCE 200809L
#include <assert.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "lrc_dx_cache.h"
#include "lrc_dx_dispatch.h"
#include "lrc_dx_filter.h"
#include "lrc_dx_form_val.h"
#include "lrc_dx_json_builder.h"
#include "lrc_dx_pipeline.h"
#include "lrc_dx_rate_bucket.h"
#include "lrc_dx_req_id.h"
#include "lrc_dx_res_meta.h"
#include "lrc_dx_sec_hdr.h"

typedef struct {
    int tid;
    long iters;
    LrcDxDispatcher *disp;
    LrcDxSecPolicy sec;
    _Atomic unsigned long ok_200;
    _Atomic unsigned long err_401;
    _Atomic unsigned long err_404;
    _Atomic unsigned long err_405;
    _Atomic unsigned long err_422;
    _Atomic unsigned long err_429;
    _Atomic unsigned long cache_hits;
} StormArgs;

static int h_items(LrcDxCtx *ctx, void *ud) {
    (void)ud;
    char body[256];
    LrcDxJsonBuf jb;
    lrc_dx_jb_init(&jb, body, sizeof(body));
    lrc_dx_jb_obj_start(&jb);
    lrc_dx_jb_kv_str(&jb, "resource", "orders");
    lrc_dx_jb_kv_long(&jb, "count", 128);
    lrc_dx_jb_kv_bool(&jb, "cached", 1);
    lrc_dx_jb_obj_end(&jb);
    if (jb.overflow) return lrc_dx_ctx_json_err(ctx, 500, "overflow", "json overflow");
    return lrc_dx_ctx_json_ok(ctx, 200, "data", body);
}

static int stage_check_auth(LrcDxCtx *ctx, void *ud) {
    (void)ud;
    const char *auth = lrc_dx_ctx_header(ctx, "Authorization");
    if (!auth || strcmp(auth, "Bearer ok") != 0) {
        return lrc_dx_ctx_json_err(ctx, 401, "unauthorized", "invalid token");
    }
    return 0;
}

static double now_sec(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
}

static void *storm_worker(void *arg) {
    StormArgs *a = (StormArgs *)arg;

    LrcDemoStore store;
    lrc_demo_store_init(&store, 1000 + a->tid);

    LrcDxCache cache;
    lrc_dx_cache_init(&cache);

    LrcDxRateBucket bucket;
    lrc_dx_bucket_init(&bucket, 64, 50);

    LrcDxReqIdGen req_gen;
    lrc_dx_req_id_gen_init(&req_gen, (unsigned long long)(a->tid + 1) * 100000ULL);

    LrcDxChain chain;
    lrc_dx_chain_init(&chain);
    lrc_dx_chain_add(&chain, "auth", stage_check_auth, NULL);

    unsigned long local_200 = 0, local_401 = 0, local_404 = 0, local_405 = 0, local_422 = 0, local_429 = 0;

    for (long i = 0; i < a->iters; ++i) {
        LrcRequest req;
        memset(&req, 0, sizeof(req));
        req.header_count = 1;
        snprintf(req.headers[0].key, sizeof(req.headers[0].key), "Authorization");
        snprintf(req.headers[0].val, sizeof(req.headers[0].val), (i % 17 == 0) ? "Bearer bad" : "Bearer ok");

        LrcResponse res;
        memset(&res, 0, sizeof(res));
        LrcDxCtx ctx;
        lrc_dx_ctx_init(&ctx, &req, &res, NULL);

        lrc_dx_req_id_attach(&req_gen, &ctx);
        lrc_dx_sec_apply(&a->sec, &ctx);

        unsigned long tick = (unsigned long)(i / 16);
        char client_key[32];
        snprintf(client_key, sizeof(client_key), "t%d-c%ld", a->tid, i % 8);

        if (!lrc_dx_bucket_allow(&bucket, client_key, tick)) {
            lrc_dx_ctx_json_err(&ctx, 429, "rate_limited", "slow down");
            local_429++;
            continue;
        }

        if (i % 29 == 0) {
            LrcDxValReport rep;
            lrc_dx_val_init(&rep);
            lrc_dx_val_slug(&rep, "slug", "bad slug!", 32);
            lrc_dx_val_respond_if_err(&rep, &ctx);
            local_422++;
            continue;
        }

        int rc = lrc_dx_chain_run(&chain, &ctx, "GET", "/v1/orders", NULL);
        if (rc != 0 || res.status == 401) {
            local_401++;
            continue;
        }

        const char *method = (i % 23 == 0) ? "POST" : "GET";
        const char *path = (i % 19 == 0) ? "/v1/ghost" : "/v1/orders";

        char cached[128];
        if (strcmp(method, "GET") == 0 && strcmp(path, "/v1/orders") == 0 &&
            lrc_dx_cache_get(&cache, "orders:p1", tick, cached, sizeof(cached))) {
            res.status = 200;
            local_200++;
        } else {
            lrc_dx_dispatch_exec(a->disp, &ctx, method, path);
            if (res.status == 200) {
                lrc_dx_cache_put(&cache, "orders:p1", "{\"ok\":1}", tick, 4);
                local_200++;
            } else if (res.status == 405) {
                local_405++;
            } else {
                local_404++;
            }
        }

        if ((i % 4096) == 0) {
            LrcDxFilterSpec spec = {
                .contains = "",
                .active_only = 0,
                .sort = LRC_SORT_ID_DESC,
                .page = 1,
                .per_page = 16
            };
            int ids[16];
            size_t cnt = 0;
            LrcDxPageMeta meta;
            (void)lrc_demo_filter_query(&store, &spec, ids, 16, &cnt, &meta);
            lrc_dx_res_set_etag_bytes(&ctx, ids, cnt * sizeof(int));
        }
    }

    atomic_fetch_add(&a->ok_200, local_200);
    atomic_fetch_add(&a->err_401, local_401);
    atomic_fetch_add(&a->err_404, local_404);
    atomic_fetch_add(&a->err_405, local_405);
    atomic_fetch_add(&a->err_422, local_422);
    atomic_fetch_add(&a->err_429, local_429);
    atomic_fetch_add(&a->cache_hits, cache.hits);
    return NULL;
}

int main(void) {
    int threads = 4;
    long iters = 250000;
    const char *env_t = getenv("STORM_THREADS");
    const char *env_i = getenv("STORM_ITERS");
    if (env_t && atoi(env_t) > 0 && atoi(env_t) <= 32) threads = atoi(env_t);
    if (env_i && atol(env_i) > 0) iters = atol(env_i);

    LrcDxDispatcher disp;
    lrc_dx_dispatch_init(&disp);
    assert(lrc_dx_dispatch_on(&disp, "GET", "/v1/orders", h_items, NULL) == 0);

    StormArgs args;
    memset(&args, 0, sizeof(args));
    args.iters = iters;
    args.disp = &disp;
    args.sec = lrc_dx_sec_policy_default();

    pthread_t *tids = calloc((size_t)threads, sizeof(pthread_t));
    StormArgs *targs = calloc((size_t)threads, sizeof(StormArgs));
    assert(tids && targs);

    double t0 = now_sec();
    for (int t = 0; t < threads; ++t) {
        targs[t] = args;
        targs[t].tid = t;
        assert(pthread_create(&tids[t], NULL, storm_worker, &targs[t]) == 0);
    }

    unsigned long tot_200 = 0, tot_401 = 0, tot_404 = 0, tot_405 = 0, tot_422 = 0, tot_429 = 0, tot_hits = 0;
    for (int t = 0; t < threads; ++t) {
        pthread_join(tids[t], NULL);
        tot_200 += atomic_load(&targs[t].ok_200);
        tot_401 += atomic_load(&targs[t].err_401);
        tot_404 += atomic_load(&targs[t].err_404);
        tot_405 += atomic_load(&targs[t].err_405);
        tot_422 += atomic_load(&targs[t].err_422);
        tot_429 += atomic_load(&targs[t].err_429);
        tot_hits += atomic_load(&targs[t].cache_hits);
    }
    double elapsed = now_sec() - t0;
    unsigned long total_ops = (unsigned long)threads * (unsigned long)iters;
    double ops_per_sec = elapsed > 0.0 ? (double)total_ops / elapsed : 0.0;

    printf("[STORM] threads=%d total_ops=%lu elapsed=%.3fs ops_per_sec=%.0f "
           "200=%lu 401=%lu 404=%lu 405=%lu 422=%lu 429=%lu cache_hits=%lu\n",
           threads, total_ops, elapsed, ops_per_sec,
           tot_200, tot_401, tot_404, tot_405, tot_422, tot_429, tot_hits);

    free(tids);
    free(targs);
    return 0;
}
