#include "lrc_dx_audit.h"
#include <stdio.h>
#include <string.h>

void lrc_dx_audit_init(LrcDxAuditLog *log) {
    if (!log) return;
    memset(log, 0, sizeof(*log));
}

void lrc_dx_audit_record(LrcDxAuditLog *log, const char *method, const char *path, int status) {
    if (!log) return;
    size_t idx = log->head % LRC_DX_AUDIT_SLOTS;
    LrcDxAuditEntry *e = &log->entries[idx];
    e->seq = ++log->total_requests;
    e->status = status;
    snprintf(e->method, sizeof(e->method), "%s", method ? method : "GET");
    snprintf(e->path, sizeof(e->path), "%s", path ? path : "/");
    log->head += 1;

    if (status >= 200 && status < 300) log->status_2xx += 1;
    else if (status >= 400 && status < 500) log->status_4xx += 1;
    else if (status >= 500) log->status_5xx += 1;
}

size_t lrc_dx_audit_export_metrics(const LrcDxAuditLog *log, char *out, size_t out_cap) {
    if (!log || !out || out_cap == 0) return 0;
    int n = snprintf(out, out_cap,
                     "lrc_requests_total %lu\n"
                     "lrc_status_2xx %lu\n"
                     "lrc_status_4xx %lu\n"
                     "lrc_status_5xx %lu\n",
                     log->total_requests, log->status_2xx, log->status_4xx, log->status_5xx);
    if (n < 0) {
        out[0] = '\0';
        return 0;
    }
    if ((size_t)n >= out_cap) return out_cap - 1;
    return (size_t)n;
}
