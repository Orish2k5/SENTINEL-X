#ifndef SX_MESSAGE_ID_H
#define SX_MESSAGE_ID_H

#include <stdbool.h>
#include <stdint.h>

#include "sx_outbound.h"

/*
 * Deterministic UUIDv8 generator for STM32 outbound EnvelopeV1 messages.
 * The 128-bit value is derived from HMAC-SHA-256(DeviceKey, device_id ||
 * outbound_sequence || domain_separator). A persistent outbound sequence
 * therefore gives a stable, collision-resistant ID without relying on an
 * unverified MCU entropy source.
 */
typedef struct {
    const sx_outbound_t *outbound;
    uint8_t device_id[SX_SIZE_DEVICE_ID];
    uint8_t key_id;
    sx_key_provider_t key_provider;
    sx_outbound_hmac_sign_fn sign;
    void *sign_context;
} sx_message_id_generator_t;

bool sx_message_id_generator_init(
    sx_message_id_generator_t *generator,
    const sx_outbound_t *outbound,
    const uint8_t device_id[SX_SIZE_DEVICE_ID],
    uint8_t key_id,
    const sx_key_provider_t *key_provider,
    sx_outbound_hmac_sign_fn sign,
    void *sign_context);

/* Callback compatible with sx_outbound_message_id_fn. */
bool sx_message_id_generate(void *context,
                            uint8_t message_id[SX_SIZE_MESSAGE_ID]);

#endif /* SX_MESSAGE_ID_H */
