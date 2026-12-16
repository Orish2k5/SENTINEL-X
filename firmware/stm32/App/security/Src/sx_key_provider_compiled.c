#include "sx_key_provider_compiled.h"

#include <string.h>

#include "sx_device_key_config.h"

#if !defined(SX_DEVICE_KEY_ID) || \
    !defined(SX_DEVICE_KEY_BYTE_COUNT) || \
    !defined(SX_DEVICE_KEY_BYTES)
#error "Device key configuration is missing. Run the provisioning tool locally."
#endif

#if SX_DEVICE_KEY_BYTE_COUNT != SX_DEVICE_KEY_SIZE
#error "SENTINEL-X Device Key must contain exactly 32 bytes."
#endif

/*
 * PROTOTYPE ONLY:
 * This constant is embedded in firmware Flash. RDP1 may restrict external
 * readout, but it is not a secure element and does not protect against every
 * physical or privileged attack. Do not use this implementation as a claim
 * of production-grade key protection.
 */
static const uint8_t sx_device_key[SX_DEVICE_KEY_SIZE] =
    SX_DEVICE_KEY_BYTES;

static void sx_key_wipe(uint8_t *buffer, size_t length)
{
    volatile uint8_t *p = (volatile uint8_t *)buffer;
    while (length > 0u) {
        *p++ = 0u;
        --length;
    }
}

static bool sx_key_provider_get_key(
    void *context,
    uint8_t key_id,
    uint8_t key_out[SX_DEVICE_KEY_SIZE])
{
    (void)context;

    if (key_out == NULL) {
        return false;
    }

    /* Never leave stale key bytes in the caller's output buffer on failure. */
    sx_key_wipe(key_out, SX_DEVICE_KEY_SIZE);

    if (key_id != SX_DEVICE_KEY_ID) {
        return false;
    }

    (void)memcpy(key_out, sx_device_key, SX_DEVICE_KEY_SIZE);
    return true;
}

void sx_key_provider_compiled_bind(sx_key_provider_t *provider)
{
    if (provider == NULL) {
        return;
    }

    provider->context = NULL;
    provider->get_key = sx_key_provider_get_key;
}
