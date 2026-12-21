#ifndef SX_BRIDGE_CORE_H
#define SX_BRIDGE_CORE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SX_ENVELOPE_HEADER_SIZE       49u
#define SX_ENVELOPE_HMAC_SIZE         32u
#define SX_ENVELOPE_PAYLOAD_MAX       128u
#define SX_ENVELOPE_MIN_SIZE          81u
#define SX_ENVELOPE_MAX_SIZE          209u
#define SX_LINK_STATUS_PAYLOAD_SIZE   7u

#define SX_ENVELOPE_MAGIC_0           0x53u /* 'S' */
#define SX_ENVELOPE_MAGIC_1           0x58u /* 'X' */
#define SX_ENVELOPE_VERSION_1         0x01u

#define SX_MSG_TYPE_CMD               0x01u
#define SX_MSG_TYPE_ACK               0x02u
#define SX_MSG_TYPE_EVENT             0x03u
#define SX_MSG_TYPE_POLICY_UPDATE     0x04u
#define SX_MSG_TYPE_STATUS            0x05u

typedef enum {
    SX_BRIDGE_UPLINK_REJECT = 0,
    SX_BRIDGE_UPLINK_ACK,
    SX_BRIDGE_UPLINK_EVENT,
    SX_BRIDGE_UPLINK_STATUS
} sx_bridge_uplink_route_t;

/*
 * Structural validation only. This function deliberately DOES NOT verify
 * Envelope HMAC: ESP32 has no Device Key and is not the security endpoint.
 */
bool sx_bridge_validate_envelope(const uint8_t *envelope,
                                 size_t envelope_length,
                                 uint8_t *message_type_out);

/* Create/compare the 16-byte, zero-padded ASCII device_id field. */
bool sx_bridge_make_device_id(uint8_t out[16], const char *ascii_device_id);
bool sx_bridge_envelope_matches_device(const uint8_t *envelope,
                                       size_t envelope_length,
                                       const uint8_t expected_device_id[16]);

/* Classify only STM32 -> Edge message types. */
sx_bridge_uplink_route_t sx_bridge_classify_uplink(
    const uint8_t *envelope,
    size_t envelope_length);

/* Accept only Edge -> STM32 command/policy envelopes for UART forwarding. */
bool sx_bridge_is_allowed_downlink(const uint8_t *envelope,
                                   size_t envelope_length);

/* Build the 7-byte LINK_STATUS payload; reserved byte is always zero. */
void sx_bridge_build_link_status_payload(bool wifi_online,
                                         bool mqtt_online,
                                         uint32_t uptime_ms,
                                         uint8_t out[SX_LINK_STATUS_PAYLOAD_SIZE]);

#ifdef __cplusplus
}
#endif

#endif /* SX_BRIDGE_CORE_H */
