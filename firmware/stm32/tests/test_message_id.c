#include "sx_message_id.h"

#include <stdio.h>
#include <string.h>

static unsigned int checks;
static unsigned int failures;
static bool key_available = true;

#define CHECK(expr, label) do { \
    checks++; \
    if (expr) printf("[PASS] %s\n", label); \
    else { failures++; printf("[FAIL] %s\n", label); } \
} while (0)

static bool fake_get_key(void *context, uint8_t key_id,
                         uint8_t key_out[SX_DEVICE_KEY_SIZE])
{
    uint8_t i;
    (void)context;
    if ((key_out == NULL) || (key_id != 1u) || !key_available) {
        return false;
    }
    for (i = 0u; i < SX_DEVICE_KEY_SIZE; ++i) {
        key_out[i] = (uint8_t)(i + 1u);
    }
    return true;
}

static int fake_sign(void *context, const uint8_t key[SX_DEVICE_KEY_SIZE],
                     const uint8_t *data, size_t data_length,
                     uint8_t tag_out[SX_ENVELOPE_TAG_SIZE])
{
    size_t i;
    uint32_t state = 2166136261u;
    (void)context;
    if ((key == NULL) || (data == NULL) || (tag_out == NULL)) {
        return 0;
    }
    for (i = 0u; i < SX_DEVICE_KEY_SIZE; ++i) {
        state = (state ^ key[i]) * 16777619u;
    }
    for (i = 0u; i < data_length; ++i) {
        state = (state ^ data[i]) * 16777619u;
    }
    for (i = 0u; i < SX_ENVELOPE_TAG_SIZE; ++i) {
        state = state * 1664525u + 1013904223u;
        tag_out[i] = (uint8_t)(state >> 24);
    }
    return 1;
}

static bool uuid_has_v8_variant(const uint8_t id[SX_SIZE_MESSAGE_ID])
{
    return ((id[6] & 0xF0u) == 0x80u) && ((id[8] & 0xC0u) == 0x80u);
}

int main(void)
{
    sx_outbound_t outbound;
    sx_key_provider_t provider = {NULL, fake_get_key};
    sx_message_id_generator_t generator;
    uint8_t device_id[SX_SIZE_DEVICE_ID] = {0};
    uint8_t first[SX_SIZE_MESSAGE_ID];
    uint8_t repeated[SX_SIZE_MESSAGE_ID];
    uint8_t next[SX_SIZE_MESSAGE_ID];
    uint8_t failed[SX_SIZE_MESSAGE_ID];
    size_t i;

    for (i = 0u; i < 6u; ++i) device_id[i] = (uint8_t)"SX-001"[i];
    (void)memset(&outbound, 0, sizeof(outbound));
    outbound.ready = true;
    outbound.high_water_mark = 41u;

    CHECK(sx_message_id_generator_init(&generator, &outbound, device_id, 1u,
                                       &provider, fake_sign, NULL),
          "Generator initialises with outbound journal context");
    CHECK(sx_message_id_generate(&generator, first),
          "UUIDv8 is generated successfully");
    CHECK(uuid_has_v8_variant(first),
          "Generated ID carries UUIDv8 version and RFC variant bits");
    CHECK(sx_message_id_generate(&generator, repeated) &&
          memcmp(first, repeated, sizeof(first)) == 0,
          "Same device key and next sequence reproduce the same ID");

    outbound.high_water_mark++;
    CHECK(sx_message_id_generate(&generator, next),
          "Next persistent sequence generates another ID");
    CHECK(memcmp(first, next, sizeof(first)) != 0,
          "Different sequence produces a different outbound ID");
    CHECK(uuid_has_v8_variant(next),
          "Second ID also carries UUIDv8 version and variant bits");

    outbound.high_water_mark = UINT64_MAX;
    (void)memset(failed, 0xA5, sizeof(failed));
    CHECK(!sx_message_id_generate(&generator, failed),
          "Sequence exhaustion is rejected");
    CHECK(memcmp(failed, (uint8_t[SX_SIZE_MESSAGE_ID]){0}, sizeof(failed)) == 0,
          "Failed generation leaves output ID zeroed");

    outbound.high_water_mark = 41u;
    key_available = false;
    (void)memset(failed, 0xA5, sizeof(failed));
    CHECK(!sx_message_id_generate(&generator, failed),
          "Missing key is rejected");
    CHECK(memcmp(failed, (uint8_t[SX_SIZE_MESSAGE_ID]){0}, sizeof(failed)) == 0,
          "Key failure leaves output ID zeroed");

    key_available = true;
    CHECK(!sx_message_id_generator_init(NULL, &outbound, device_id, 1u,
                                        &provider, fake_sign, NULL),
          "NULL generator target is rejected");

    printf("\nMessage ID checks: %u\nFailures: %u\n", checks, failures);
    return failures == 0u ? 0 : 1;
}
