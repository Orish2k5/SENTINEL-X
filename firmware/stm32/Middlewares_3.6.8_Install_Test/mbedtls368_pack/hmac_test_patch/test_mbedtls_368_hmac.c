/*
 * Host known-answer test for the Mbed TLS 3.6.8 MD/HMAC-SHA256 build.
 * RFC 4231, Test Case 1.
 */
#ifndef MBEDTLS_CONFIG_FILE
#define MBEDTLS_CONFIG_FILE "mbedtls/sx_mbedtls_config.h"
#endif

#include "mbedtls/md.h"
#include "mbedtls/version.h"

#include <stdio.h>
#include <string.h>

int main(void)
{
    static const unsigned char key[20] = {
        0x0b, 0x0b, 0x0b, 0x0b, 0x0b, 0x0b, 0x0b, 0x0b, 0x0b, 0x0b,
        0x0b, 0x0b, 0x0b, 0x0b, 0x0b, 0x0b, 0x0b, 0x0b, 0x0b, 0x0b
    };
    static const unsigned char message[] = "Hi There";
    static const unsigned char expected[32] = {
        0xb0, 0x34, 0x4c, 0x61, 0xd8, 0xdb, 0x38, 0x53,
        0x5c, 0xa8, 0xaf, 0xce, 0xaf, 0x0b, 0xf1, 0x2b,
        0x88, 0x1d, 0xc2, 0x00, 0xc9, 0x83, 0x3d, 0xa7,
        0x26, 0xe9, 0x37, 0x6c, 0x2e, 0x32, 0xcf, 0xf7
    };
    unsigned char output[32];
    const mbedtls_md_info_t *info;
    int rc;

    if (MBEDTLS_VERSION_NUMBER != 0x03060800u) {
        fprintf(stderr, "Wrong Mbed TLS version: 0x%08x\n", MBEDTLS_VERSION_NUMBER);
        return 1;
    }

    info = mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
    if (info == NULL) {
        fprintf(stderr, "SHA-256 digest descriptor is unavailable\n");
        return 2;
    }

    rc = mbedtls_md_hmac(info, key, sizeof(key), message,
                         sizeof(message) - 1u, output);
    if (rc != 0) {
        fprintf(stderr, "mbedtls_md_hmac failed: -0x%04x\n", (unsigned int)-rc);
        return 3;
    }

    if (memcmp(output, expected, sizeof(expected)) != 0) {
        fprintf(stderr, "HMAC-SHA256 known-answer test FAILED\n");
        return 4;
    }

    puts("PASS: Mbed TLS 3.6.8 HMAC-SHA256 (RFC 4231 test case 1)");
    return 0;
}
