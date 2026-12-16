#include "sx_message_id.h"

#include <string.h>

#define SX_MESSAGE_ID_INPUT_SIZE (12u + SX_SIZE_DEVICE_ID + 1u + 8u)

static const uint8_t sx_message_id_domain[12] = {
    'S', 'X', '-', 'M', 'S', 'G', '-', 'I', 'D', '-', 'V', '1'
};

static void sx_write_u64_be(uint8_t output[8], uint64_t value)
{
    uint8_t i;
    for (i = 0u; i < 8u; ++i) {
        output[i] = (uint8_t)(value >> (56u - (8u * i)));
    }
}

static void sx_secure_zero(void *memory, size_t length)
{
    volatile uint8_t *p = (volatile uint8_t *)memory;
    while (length > 0u) {
        *p++ = 0u;
        --length;
    }
}

bool sx_message_id_generator_init(
    sx_message_id_generator_t *generator,
    const sx_outbound_t *outbound,
    const uint8_t device_id[SX_SIZE_DEVICE_ID],
    uint8_t key_id,
    const sx_key_provider_t *key_provider,
    sx_outbound_hmac_sign_fn sign,
    void *sign_context)
{
    if ((generator == NULL) || (outbound == NULL) || (device_id == NULL) ||
        (key_id == 0u) || (key_provider == NULL) ||
        (key_provider->get_key == NULL) || (sign == NULL)) {
        return false;
    }

    (void)memset(generator, 0, sizeof(*generator));
    generator->outbound = outbound;
    (void)memcpy(generator->device_id, device_id, SX_SIZE_DEVICE_ID);
    generator->key_id = key_id;
    generator->key_provider = *key_provider;
    generator->sign = sign;
    generator->sign_context = sign_context;
    return true;
}

bool sx_message_id_generate(void *context,
                            uint8_t message_id[SX_SIZE_MESSAGE_ID])
{
    sx_message_id_generator_t *generator =
        (sx_message_id_generator_t *)context;
    uint8_t input[SX_MESSAGE_ID_INPUT_SIZE];
    uint8_t key[SX_DEVICE_KEY_SIZE];
    uint8_t digest[SX_ENVELOPE_TAG_SIZE];
    uint64_t high_water;
    uint64_t next_sequence;
    bool ok = false;

    if (message_id == NULL) {
        return false;
    }
    (void)memset(message_id, 0, SX_SIZE_MESSAGE_ID);
    (void)memset(input, 0, sizeof(input));
    (void)memset(key, 0, sizeof(key));
    (void)memset(digest, 0, sizeof(digest));

    if ((generator == NULL) || (generator->outbound == NULL) ||
        !generator->outbound->ready ||
        (generator->key_provider.get_key == NULL) ||
        (generator->sign == NULL)) {
        goto cleanup;
    }

    high_water = sx_outbound_high_water(generator->outbound);
    if (high_water == UINT64_MAX) {
        goto cleanup;
    }
    next_sequence = high_water + 1u;

    (void)memcpy(&input[0], sx_message_id_domain, sizeof(sx_message_id_domain));
    (void)memcpy(&input[sizeof(sx_message_id_domain)], generator->device_id,
                 SX_SIZE_DEVICE_ID);
    input[sizeof(sx_message_id_domain) + SX_SIZE_DEVICE_ID] = generator->key_id;
    sx_write_u64_be(&input[sizeof(sx_message_id_domain) + SX_SIZE_DEVICE_ID + 1u],
                    next_sequence);

    if (!generator->key_provider.get_key(generator->key_provider.context,
                                         generator->key_id, key)) {
        goto cleanup;
    }
    if (generator->sign(generator->sign_context, key, input, sizeof(input),
                        digest) != 1) {
        goto cleanup;
    }

    (void)memcpy(message_id, digest, SX_SIZE_MESSAGE_ID);
    /* RFC 9562 UUIDv8 custom-format version and RFC variant bits. */
    message_id[6] = (uint8_t)((message_id[6] & 0x0Fu) | 0x80u);
    message_id[8] = (uint8_t)((message_id[8] & 0x3Fu) | 0x80u);
    ok = true;

cleanup:
    if (!ok) {
        sx_secure_zero(message_id, SX_SIZE_MESSAGE_ID);
    }
    sx_secure_zero(input, sizeof(input));
    sx_secure_zero(key, sizeof(key));
    sx_secure_zero(digest, sizeof(digest));
    return ok;
}
