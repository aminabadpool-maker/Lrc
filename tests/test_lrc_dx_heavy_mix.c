#include <assert.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "lrc_dx_auth.h"
#include "lrc_dx_audit.h"
#include "lrc_dx_crud_ext.h"
#include "lrc_dx_json_obj.h"
#include "lrc_dx_query_ex.h"
#include "lrc_dx_router.h"

typedef struct {
    int tid;
    int iters;
    unsigned long ok_2xx;
    unsigned long err_4xx;
    unsigned long err_5xx;
} WorkerArg;

static pthread_mutex_t g_audit_mtx = PTHREAD_MUTEX_INITIALIZER;
static LrcDxAuditLog g_audit;

static int h_index(LrcDxCtx *ctx, int path_id, void *ud) {
    (void)path_id;
    return lrc_demo_index((LrcDemoStore *)ud, ctx);
}

static int h_show(LrcDxCtx *ctx, int path_id, void *ud) {
    return lrc_demo_show((LrcDemoStore *)ud, ctx, path_id);
}

static void *worker_fn(void *arg) {
    WorkerArg *w = (WorkerArg *)arg;
    LrcDemoStore store;
    lrc_demo_store_init(&store, 100000000);

    LrcDxRouter router;
    lrc_dx_router_init(&router);
    lrc_dx_router_add(&router, "GET", "/api/items", h_index, &store);
    lrc_dx_router_add(&router, "GET", "/api/items/{id}", h_show, &store);

    LrcRequest req;
    memset(&req, 0, sizeof(req));
    req.header_count = 2;
    snprintf(req.headers[0].key, sizeof(req.headers[0].key), "Authorization");
    snprintf(req.headers[1].key, sizeof(req.headers[1].key), "X-Env");
    snprintf(req.headers[1].val, sizeof(req.headers[1].val), "prod");
    snprintf(req.query_raw, sizeof(req.query_raw), "q=orders%%20api+v2&page=1&per_page=16");

    LrcResponse res;
    LrcDxCtx ctx;

    /* تست لبه‌های احراز هویت و کوئری */
    snprintf(req.headers[0].val, sizeof(req.headers[0].val), "Bearer wrong");
    lrc_dx_ctx_init(&ctx, &req, &res, NULL);
    if (lrc_dx_auth_check_bearer_exact(&ctx, "tok_ok") == 403) w->err_4xx++;

    snprintf(req.headers[0].val, sizeof(req.headers[0].val), "Bearer tok_ok");
    char q_out[128];
    lrc_dx_query_get_str(req.query_raw, "q", q_out, sizeof(q_out));

    /* تست پر شدنِ اسلات‌ها و بازیافت */
    for (int s = 0; s < LRC_DEMO_SLOTS + 4; ++s) {
        char title[64];
        snprintf(title, sizeof(title), "Item-%d-%d", w->tid, s);
        lrc_dx_ctx_init(&ctx, &req, &res, NULL);
        int rc = lrc_demo_store_create(&store, &ctx, title);
        if (s < LRC_DEMO_SLOTS) {
            if (rc == 201 || res.status == 201) w->ok_2xx++;
        } else {
            if (rc == 507 || res.status == 507) w->err_5xx++;
        }
    }

    for (int i = 0; i < w->iters; ++i) {
        lrc_dx_ctx_init(&ctx, &req, &res, NULL);
        int op = i % 5;
        int rc = 0;
        const char *path = "/api/items";

        if (op == 0) {
            path = "/api/items";
            rc = lrc_dx_router_dispatch(&router, &ctx, "GET", path);
        } else if (op == 1) {
            path = "/api/items/1";
            rc = lrc_dx_router_dispatch(&router, &ctx, "GET", path);
        } else if (op == 2) {
            path = "/api/items/1";
            char upd[64];
            snprintf(upd, sizeof(upd), "Paid-%d", i % 1024);
            rc = lrc_demo_update_title(&store, &ctx, 1, upd);
        } else if (op == 3) {
            path = "/api/items/search";
            rc = lrc_demo_search_titles(&store, &ctx, "Paid");
        } else {
            path = "/api/items/999999";
            rc = lrc_dx_router_dispatch(&router, &ctx, "GET", path);
        }

        if (res.status >= 200 && res.status < 300) w->ok_2xx++;
        else if (res.status >= 400 && res.status < 500) w->err_4xx++;
        else if (res.status >= 500) w->err_5xx++;

        if ((i & 31) == 0) {
            pthread_mutex_lock(&g_audit_mtx);
            lrc_dx_audit_record(&g_audit, "GET", path, res.status);
            pthread_mutex_unlock(&g_audit_mtx);
        }
        (void)rc;
    }

    /* آزادسازی اسلات‌ها برای تست recycle */
    for (int id = 1; id <= store.next_id; ++id) {
        lrc_dx_ctx_init(&ctx, &req, &res, NULL);
        (void)lrc_demo_destroy(&store, &ctx, id);
    }

    return NULL;
}

int main(void) {
    lrc_dx_audit_init(&g_audit);

    const int threads = 4;
    const int iters_per_thread = 150000;
    pthread_t th[4];
    WorkerArg args[4];

    struct timespec t0, t1;
    clock_gettime(CLOCK_MONOTONIC, &t0);

    for (int i = 0; i < threads; ++i) {
        args[i].tid = i;
        args[i].iters = iters_per_thread;
        args[i].ok_2xx = 0;
        args[i].err_4xx = 0;
        args[i].err_5xx = 0;
        assert(pthread_create(&th[i], NULL, worker_fn, &args[i]) == 0);
    }
    for (int i = 0; i < threads; ++i) {
        assert(pthread_join(th[i], NULL) == 0);
    }

    clock_gettime(CLOCK_MONOTONIC, &t1);
    double sec = (double)(t1.tv_sec - t0.tv_sec) + (double)(t1.tv_nsec - t0.tv_nsec) / 1e9;

    unsigned long ok = 0, e4 = 0, e5 = 0;
    for (int i = 0; i < threads; ++i) {
        ok += args[i].ok_2xx;
        e4 += args[i].err_4xx;
        e5 += args[i].err_5xx;
    }

    char metrics[512];
    lrc_dx_audit_export_metrics(&g_audit, metrics, sizeof(metrics));

    long total_ops = (long)threads * iters_per_thread;
    printf("[OK] heavy_mix threads=%d total_ops=%ld elapsed=%.3fs ops_per_sec=%.0f ok_2xx=%lu err_4xx=%lu err_5xx=%lu\n",
           threads, total_ops, sec, sec > 0 ? (double)total_ops / sec : 0.0, ok, e4, e5);
    return 0;
}
