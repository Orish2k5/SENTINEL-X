#include "sx_key_provider_compiled.h"

#include <stdio.h>
#include <string.h>

static unsigned int checks;
static unsigned int failures;

#define CHECK(condition, description)                \
    do {                                             \
        checks++;                                    \
        if (!(condition)) {                          \
            failures++;                              \
            printf("[FAIL] %s\n", description);     \
        } else {                                     \
            printf("[PASS] %s\n", description);     \
        }                                            \
    } while (0)

static const uint8_t expected_key[SX_DEVICE_KEY_SIZE] = {
    0x00u, 0x01u, 0x02u, 0x03u,
    0x04u, 0x05u, 0x06u, 0x07u,
    0x08u, 0x09u, 0x0Au, 0x0Bu,
    0x0Cu, 0x0Du, 0x0Eu, 0x0Fu,
    0x10u, 0x11u, 0x12u, 0x13u,
    0x14u, 0x15u, 0x16u, 0x17u,
    0x18u, 0x19u, 0x1Au, 0x1Bu,
    0x1Cu, 0x1Du, 0x1Eu, 0x1Fu
};

static bool all_zero(const uint8_t *data, size_t length)
{
    size_t i;
    for (i = 0u; i < length; ++i) {
        if (data[i] != 0u) {
            return false;
        }
    }
    return true;
}

int main(void)
{
    sx_key_provider_t provider = {0};
    uint8_t key[SX_DEVICE_KEY_SIZE];

    (void)memset(key, 0xA5, sizeof(key));
    sx_key_provider_compiled_bind(&provider);

    CHECK(provider.get_key != NULL,
          "Provider callback is registered");

    CHECK(provider.get_key(provider.context, 1u, key),
          "Provisioned key ID is accepted");

    CHECK(memcmp(key, expected_key, sizeof(key)) == 0,
          "Retrieved key matches the expected 32-byte fixture");

    (void)memset(key, 0xA5, sizeof(key));
    CHECK(!provider.get_key(provider.context, 2u, key),
          "Unknown key ID is rejected");
    CHECK(all_zero(key, sizeof(key)),
          "Output buffer is zeroed when key ID is rejected");

    CHECK(!provider.get_key(provider.context, 1u, NULL),
          "NULL output buffer is rejected");

    sx_key_provider_compiled_bind(NULL);
    CHECK(true, "NULL provider binding is handled safely");

    printf("\nKey Provider checks: %u\n", checks);
    printf("Failures: %u\n", failures);
    return failures == 0u ? 0 : 1;
}
