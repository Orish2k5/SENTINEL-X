/*
 * SENTINEL-X host test for the real sx_crypto_mbedtls adapter.
 * Uses only the public test vector from INTERFACE_CONTRACTS_v1.0.
 * NEVER use this public test key in a deployed device.
 */

#include "sx_crypto_mbedtls.h"
#include "mbedtls/version.h"

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static unsigned int checks;
static unsigned int failures;

#define CHECK(condition, label) do {                                      \
    ++checks;                                                              \
    if (!(condition)) {                                                    \
        ++failures;                                                        \
        (void)printf("FAIL: %s\n", (label));                               \
    }                                                                      \
} while (0)

static int hex_nibble(char c)
{
    if ((c >= '0') && (c <= '9')) return (int)(c - '0');
    if ((c >= 'a') && (c <= 'f')) return (int)(c - 'a') + 10;
    if ((c >= 'A') && (c <= 'F')) return (int)(c - 'A') + 10;
    return -1;
}

static int decode_hex(const char *hex, uint8_t *output,
                      size_t output_capacity, size_t *output_length)
{
    size_t hex_length;
    size_t i;

    if ((hex == NULL) || (output == NULL) || (output_length == NULL)) {
        return 0;
    }

    hex_length = strlen(hex);
    if (((hex_length & 1u) != 0u) || ((hex_length / 2u) > output_capacity)) {
        return 0;
    }

    for (i = 0u; i < hex_length / 2u; ++i) {
        int high = hex_nibble(hex[2u * i]);
        int low = hex_nibble(hex[(2u * i) + 1u]);
        if ((high < 0) || (low < 0)) {
            return 0;
        }
        output[i] = (uint8_t)(((unsigned int)high << 4) | (unsigned int)low);
    }

    *output_length = hex_length / 2u;
    return 1;
}

int main(void)
{
    static const char key_hex[] =
        "000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f";
    static const char authenticated_hex[] =
        "5358010153582d30303100000000000000000000010000000000000001"
        "123e4567e89b12d3a456426614174000000100020101";
    static const char expected_tag_hex[] =
        "96a09046cc1f69b877c97df4ea4b58bab89eae59560a4b92fffd374f91e570ea";

    uint8_t key[32];
    uint8_t authenticated_bytes[128];
    uint8_t expected_tag[32];
    uint8_t mutated_bytes[128];
    uint8_t mutated_tag[32];
    size_t key_length = 0u;
    size_t authenticated_length = 0u;
    size_t tag_length = 0u;

    CHECK(MBEDTLS_VERSION_NUMBER == 0x03060800u,
          "compiled against Mbed TLS 3.6.8");

    CHECK(decode_hex(key_hex, key, sizeof(key), &key_length) && key_length == 32u,
          "decode 32-byte public test key");
    CHECK(decode_hex(authenticated_hex, authenticated_bytes,
                     sizeof(authenticated_bytes), &authenticated_length) &&
          authenticated_length == 51u,
          "decode authenticated EnvelopeV1 bytes (51 bytes)");
    CHECK(decode_hex(expected_tag_hex, expected_tag,
                     sizeof(expected_tag), &tag_length) && tag_length == 32u,
          "decode expected HMAC tag (32 bytes)");

    if ((key_length != 32u) || (authenticated_length != 51u) ||
        (tag_length != 32u)) {
        (void)puts("Cannot run adapter tests because the public vector is malformed.");
        return 2;
    }

    CHECK(sx_crypto_verify_hmac_sha256(key, key_length,
                                       authenticated_bytes, authenticated_length,
                                       expected_tag) == 1,
          "valid SENTINEL-X EnvelopeV1 HMAC is accepted");

    (void)memcpy(mutated_bytes, authenticated_bytes, authenticated_length);
    mutated_bytes[0] ^= 0x01u;
    CHECK(sx_crypto_verify_hmac_sha256(key, key_length,
                                       mutated_bytes, authenticated_length,
                                       expected_tag) == 0,
          "one-bit mutation in authenticated bytes is rejected");

    (void)memcpy(mutated_tag, expected_tag, sizeof(mutated_tag));
    mutated_tag[31] ^= 0x01u;
    CHECK(sx_crypto_verify_hmac_sha256(key, key_length,
                                       authenticated_bytes, authenticated_length,
                                       mutated_tag) == 0,
          "one-bit mutation in received tag is rejected");

    CHECK(sx_crypto_mbedtls_verify_callback(NULL, key,
                                             authenticated_bytes,
                                             authenticated_length,
                                             expected_tag) == 1,
          "App Core crypto callback accepts valid tag");

    CHECK(sx_crypto_verify_hmac_sha256(key, 31u,
                                       authenticated_bytes, authenticated_length,
                                       expected_tag) == 0,
          "non-32-byte device key is rejected");

    CHECK(sx_crypto_verify_hmac_sha256(NULL, key_length,
                                       authenticated_bytes, authenticated_length,
                                       expected_tag) == 0,
          "NULL key is rejected");

    (void)printf("SENTINEL-X Mbed TLS adapter tests: %u checks, %u failures\n",
                 checks, failures);
    if (failures == 0u) {
        (void)puts("PASS: real sx_crypto_mbedtls adapter with protocol vector SX-HMAC-001");
        return 0;
    }
    return 1;
}
