#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "lrc_dx_guard.h"

int main(void) {
    LrcResponse res;
    memset(&res, 0, sizeof(res));
    assert(lrc_dx_abort_json(&res, 401, "unauthorized", "bad \"token\"") == 401);
    assert(lrc_dx_reply_kv_safe(&res, 200, "status", "ok") == 0);

    char huge[3000];
    memset(huge, 'a', sizeof(huge) - 1);
    huge[sizeof(huge) - 1] = '\0';
    assert(lrc_dx_reply_kv_safe(&res, 200, "blob", huge) == -1);

    printf("[OK] test_lrc_dx_guard passed\n");
    return 0;
}
