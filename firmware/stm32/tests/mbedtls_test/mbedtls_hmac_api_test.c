
#include "sx_crypto_mbedtls.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

/*
 * Public SENTINEL-X interoperability test vector SX-HMAC-001.
 * NEVER use this key as a production device key.
 */

static const uint8_t test_key[32] = {
    0x00u, 0x01u, 0x02u, 0x03u, 0x04u, 0x05u, 0x06u, 0x07u,
    0x08u, 0x09u, 0x0Au, 0x0Bu, 0x0Cu, 0x0Du, 0x0Eu, 0x0Fu,
    0x10u, 0x11u, 0x12u, 0x13u, 0x14u, 0x15u, 0x16u, 0x17u,
    0x18u, 0x19u, 0x1Au, 0x1Bu, 0x1Cu, 0x1Du, 0x1Eu, 0x1Fu
};

static const uint8_t authenticated_bytes[51] = {
    0x53u, 0x58u, 0x01u, 0x01u, 0x53u, 0x58u, 0x2Du, 0x30u,
    0x30u, 0x31u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u,
    0x00u, 0x00u, 0x00u, 0x00u, 0x01u, 0x00u, 0x00u, 0x00u,
    0x00u, 0x00u, 0x00u, 0x00u, 0x01u, 0x12u, 0x3Eu, 0x45u,
    0x67u, 0xE8u, 0x9Bu, 0x12u, 0xD3u, 0xA4u, 0x56u, 0x42u,
    0x66u, 0x14u, 0x17u, 0x40u, 0x00u, 0x00u, 0x01u, 0x00u,
    0x02u, 0x01u, 0x01u
};

static const uint8_t expected_tag[32] = {
    0x96u, 0xA0u, 0x90u, 0x46u, 0xCCu, 0x1Fu, 0x69u, 0xB8u,
    0x77u, 0xC9u, 0x7Du, 0xF4u, 0xEAu, 0x4Bu, 0x58u, 0xBAu,
    0xB8u, 0x9Eu, 0xAEu, 0x59u, 0x56u, 0x0Au, 0x4Bu, 0x92u,
    0xFFu, 0xFDu, 0x37u, 0x4Fu, 0x91u, 0xE5u, 0x70u, 0xEAu
};

static unsigned int checks;
static unsigned int failures;

#define CHECK(condition, description)                 \
    do {                                              \
        checks++;                                     \
        if (!(condition)) {                           \
            failures++;                               \
            printf("[FAIL] %s\n", description);       \
        } else {                                      \
            printf("[PASS] %s\n", description);       \
        }                                             \
    } while (0)

int main(void)
{
    uint8_t mutated_message[sizeof(authenticated_bytes)];
    uint8_t mutated_tag[sizeof(expected_tag)];
    uint8_t wrong_key[sizeof(test_key)];

    printf("SENTINEL-X: Mbed TLS HMAC API test\n");
    printf("Vector: SX-HMAC-001\n\n");

    /* Test 1: Correct message, key and tag. */
    CHECK(
        sx_crypto_verify_hmac_sha256(
            test_key,
            sizeof(test_key),
            authenticated_bytes,
            sizeof(authenticated_bytes),
            expected_tag
        ) == 1,
        "Valid HMAC is accepted"
    );

    /* Test 2: Change one bit of authenticated data. */
    memcpy(mutated_message, authenticated_bytes,
           sizeof(authenticated_bytes));
    mutated_message[0] ^= 0x01u;

    CHECK(
        sx_crypto_verify_hmac_sha256(
            test_key,
            sizeof(test_key),
            mutated_message,
            sizeof(mutated_message),
            expected_tag
        ) == 0,
        "Modified message is rejected"
    );

    /* Test 3: Change one bit of the received tag. */
    memcpy(mutated_tag, expected_tag, sizeof(expected_tag));
    mutated_tag[0] ^= 0x01u;

    CHECK(
        sx_crypto_verify_hmac_sha256(
            test_key,
            sizeof(test_key),
            authenticated_bytes,
            sizeof(authenticated_bytes),
            mutated_tag
        ) == 0,
        "Modified HMAC tag is rejected"
    );

    /* Test 4: Use a different 32-byte key. */
    memcpy(wrong_key, test_key, sizeof(test_key));
    wrong_key[0] ^= 0x01u;

    CHECK(
        sx_crypto_verify_hmac_sha256(
            wrong_key,
            sizeof(wrong_key),
            authenticated_bytes,
            sizeof(authenticated_bytes),
            expected_tag
        ) == 0,
        "Incorrect key is rejected"
    );

    /* Test 5: Device key must have exactly 32 bytes. */
    CHECK(
        sx_crypto_verify_hmac_sha256(
            test_key,
            sizeof(test_key) - 1u,
            authenticated_bytes,
            sizeof(authenticated_bytes),
            expected_tag
        ) == 0,
        "Invalid key length is rejected"
    );

    /* Test 6: Check the callback used by App Core. */
    CHECK(
        sx_crypto_mbedtls_verify_callback(
            NULL,
            test_key,
            authenticated_bytes,
            sizeof(authenticated_bytes),
            expected_tag
        ) == 1,
        "App Core crypto callback accepts valid HMAC"
    );

    /* Test 7-9: Invalid pointers must be rejected. */
    CHECK(
        sx_crypto_verify_hmac_sha256(
            NULL, sizeof(test_key),
            authenticated_bytes, sizeof(authenticated_bytes),
            expected_tag
        ) == 0,
        "NULL key is rejected"
    );

    CHECK(
        sx_crypto_verify_hmac_sha256(
            test_key, sizeof(test_key),
            NULL, sizeof(authenticated_bytes),
            expected_tag
        ) == 0,
        "NULL authenticated message is rejected"
    );

    CHECK(
        sx_crypto_verify_hmac_sha256(
            test_key, sizeof(test_key),
            authenticated_bytes, sizeof(authenticated_bytes),
            NULL
        ) == 0,
        "NULL tag is rejected"
    );

    printf("\n----------------------------------\n");
    printf("HMAC checks: %u\n", checks);
    printf("Failures:    %u\n", failures);
    printf("----------------------------------\n");

    return failures == 0u ? 0 : 1;
}
