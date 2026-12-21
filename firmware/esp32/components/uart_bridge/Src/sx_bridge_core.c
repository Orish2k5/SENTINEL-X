#include "sx_bridge_core.h"

#include <string.h>

bool sx_bridge_validate_envelope(const uint8_t *envelope,
                                 size_t envelope_length,
                                 uint8_t *message_type_out)
{
    uint16_t payload_length;
    size_t expected_length;
    uint8_t message_type;

    if ((envelope == NULL) ||
        (envelope_length < SX_ENVELOPE_MIN_SIZE) ||
        (envelope_length > SX_ENVELOPE_MAX_SIZE)) {
        return false;
    }

    if ((envelope[0] != SX_ENVELOPE_MAGIC_0) ||
        (envelope[1] != SX_ENVELOPE_MAGIC_1) ||
        (envelope[2] != SX_ENVELOPE_VERSION_1)) {
        return false;
    }

    message_type = envelope[3];
    if ((message_type < SX_MSG_TYPE_CMD) ||
        (message_type > SX_MSG_TYPE_STATUS)) {
        return false;
    }

    payload_length = (uint16_t)(((uint16_t)envelope[47] << 8) | envelope[48]);
    if (payload_length > SX_ENVELOPE_PAYLOAD_MAX) {
        return false;
    }

    expected_length = SX_ENVELOPE_HEADER_SIZE +
                      (size_t)payload_length + SX_ENVELOPE_HMAC_SIZE;
    if (expected_length != envelope_length) {
        return false;
    }

    if (message_type_out != NULL) {
        *message_type_out = message_type;
    }
    return true;
}


bool sx_bridge_make_device_id(uint8_t out[16], const char *ascii_device_id)
{
    size_t i;

    if ((out == NULL) || (ascii_device_id == NULL)) {
        return false;
    }
    (void)memset(out, 0, 16u);
    if (ascii_device_id[0] == '\0') {
        return false;
    }
    for (i = 0u; (i < 16u) && (ascii_device_id[i] != '\0'); ++i) {
        const unsigned char ch = (unsigned char)ascii_device_id[i];
        if ((ch < 0x21u) || (ch > 0x7Eu) || ((ch >= 'a') && (ch <= 'z'))) {
            (void)memset(out, 0, 16u);
            return false;
        }
        out[i] = (uint8_t)ch;
    }
    if (i == 16u && ascii_device_id[i] != '\0') {
        (void)memset(out, 0, 16u);
        return false;
    }
    return true;
}

bool sx_bridge_envelope_matches_device(const uint8_t *envelope,
                                       size_t envelope_length,
                                       const uint8_t expected_device_id[16])
{
    if ((expected_device_id == NULL) ||
        !sx_bridge_validate_envelope(envelope, envelope_length, NULL)) {
        return false;
    }
    return memcmp(&envelope[4], expected_device_id, 16u) == 0;
}

sx_bridge_uplink_route_t sx_bridge_classify_uplink(
    const uint8_t *envelope,
    size_t envelope_length)
{
    uint8_t message_type = 0u;

    if (!sx_bridge_validate_envelope(envelope, envelope_length, &message_type)) {
        return SX_BRIDGE_UPLINK_REJECT;
    }

    switch (message_type) {
    case SX_MSG_TYPE_ACK:
        return SX_BRIDGE_UPLINK_ACK;
    case SX_MSG_TYPE_EVENT:
        return SX_BRIDGE_UPLINK_EVENT;
    case SX_MSG_TYPE_STATUS:
        return SX_BRIDGE_UPLINK_STATUS;
    default:
        /* CMD and POLICY_UPDATE are never valid STM32-originated uplinks. */
        return SX_BRIDGE_UPLINK_REJECT;
    }
}

bool sx_bridge_is_allowed_downlink(const uint8_t *envelope,
                                   size_t envelope_length)
{
    uint8_t message_type = 0u;

    if (!sx_bridge_validate_envelope(envelope, envelope_length, &message_type)) {
        return false;
    }

    return (message_type == SX_MSG_TYPE_CMD) ||
           (message_type == SX_MSG_TYPE_POLICY_UPDATE);
}

void sx_bridge_build_link_status_payload(bool wifi_online,
                                         bool mqtt_online,
                                         uint32_t uptime_ms,
                                         uint8_t out[SX_LINK_STATUS_PAYLOAD_SIZE])
{
    if (out == NULL) {
        return;
    }

    out[0] = wifi_online ? 1u : 0u;
    out[1] = mqtt_online ? 1u : 0u;
    out[2] = 0u; /* Reserved by Interface Contract v1.0. */
    out[3] = (uint8_t)(uptime_ms >> 24);
    out[4] = (uint8_t)(uptime_ms >> 16);
    out[5] = (uint8_t)(uptime_ms >> 8);
    out[6] = (uint8_t)uptime_ms;
}
