#ifndef LRC_DX_AUDIT_H
#define LRC_DX_AUDIT_H

#include <stddef.h>

#define LRC_DX_AUDIT_SLOTS 128

typedef struct {
    unsigned long seq;
    int status;
    char method[12];
    char path[64];
} LrcDxAuditEntry;

typedef struct {
    LrcDxAuditEntry entries[LRC_DX_AUDIT_SLOTS];
    size_t head;
    unsigned long total_requests;
    unsigned long status_2xx;
    unsigned long status_4xx;
    unsigned long status_5xx;
} LrcDxAuditLog;

void lrc_dx_audit_init(LrcDxAuditLog *log);
void lrc_dx_audit_record(LrcDxAuditLog *log, const char *method, const char *path, int status);
size_t lrc_dx_audit_export_metrics(const LrcDxAuditLog *log, char *out, size_t out_cap);

#endif
