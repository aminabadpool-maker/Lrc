#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "lrc.h"

static int check_case(const char *name, const char *hdr, size_t expected) {
    size_t got = lrc_expected_body_len(hdr, strlen(hdr));
    if (got != expected) {
        fprintf(stderr, "[FAIL] %s: got=%zu expected=%zu\n", name, got, expected);
        return 1;
    }
    return 0;
}

int main(void) {
    int failures = 0;

    failures += check_case(
        "zero",
        "POST / HTTP/1.1\r\nHost: localhost\r\nContent-Length: 0\r\n\r\n",
        0u
    );
    failures += check_case(
        "one",
        "POST / HTTP/1.1\r\nHost: localhost\r\nContent-Length: 1\r\n\r\n",
        1u
    );
    failures += check_case(
        "below_cap_8191",
        "POST / HTTP/1.1\r\nHost: localhost\r\nContent-Length: 8191\r\n\r\n",
        8191u
    );
    failures += check_case(
        "exact_cap_8192",
        "POST / HTTP/1.1\r\nHost: localhost\r\nContent-Length: 8192\r\n\r\n",
        8192u
    );
    failures += check_case(
        "above_cap_8193",
        "POST / HTTP/1.1\r\nHost: localhost\r\nContent-Length: 8193\r\n\r\n",
        8192u
    );
    failures += check_case(
        "huge_decimal",
        "POST / HTTP/1.1\r\nHost: localhost\r\nContent-Length: 99999999999999999999\r\n\r\n",
        8192u
    );
    failures += check_case(
        "uint64_max",
        "POST / HTTP/1.1\r\nHost: localhost\r\nContent-Length: 18446744073709551615\r\n\r\n",
        8192u
    );
    failures += check_case(
        "missing_header",
        "GET / HTTP/1.1\r\nHost: localhost\r\n\r\n",
        0u
    );
    failures += check_case(
        "negative_value",
        "POST / HTTP/1.1\r\nHost: localhost\r\nContent-Length: -42\r\n\r\n",
        0u
    );

    const char *sample = "GET /ping HTTP/1.1\r\nHost: localhost\r\n\r\n";
    LrcRequest req;
    memset(&req, 0, sizeof(req));
    if (lrc_parse_request(sample, strlen(sample), &req) != 0) {
        fprintf(stderr, "[FAIL] smoke lrc_parse_request failed\n");
        failures++;
    }

    if (failures != 0) {
        return 1;
    }
    printf("[OK] test_body_cap passed all boundary assertions\n");
    return 0;
}
