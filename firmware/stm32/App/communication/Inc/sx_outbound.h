#ifndef SX_OUTBOUND_H
#define SX_OUTBOUND_H
//Xây dựng ACK/STATUS/EVENT EnvelopeV1 từ dữ liệu trạng thái trong bộ nhớ đệm sang gói SX_Envelope để gửi đến Edge.
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "sx_app_core.h"
#include "sx_envelope.h"
#include "sx_replay_guard.h"

#define SX_OUTBOUND_ACK_PAYLOAD_SIZE    34u
#define SX_OUTBOUND_EVENT_PAYLOAD_SIZE  24u
#define SX_OUTBOUND_STATUS_PAYLOAD_SIZE 31u

#define SX_EVENT_AUTH_FAILURE       0x2001u
#define SX_EVENT_REPLAY_REJECT      0x2002u
#define SX_EVENT_POLICY_DENY        0x2003u
#define SX_EVENT_RATE_LIMIT         0x2004u
#define SX_EVENT_LINK_LOST          0x2005u
#define SX_EVENT_STORAGE_FAIL       0x2006u
#define SX_EVENT_POLICY_APPLIED     0x2007u
#define SX_EVENT_TAMPER             0x2008u
#define SX_EVENT_PARAM_REJECT       0x2009u
#define SX_EVENT_SAFE_MODE_ENTERED  0x200Au

#define SX_STATUS_FLAG_SAFE_MODE          0x01u
#define SX_STATUS_FLAG_UART_LINK_UP       0x02u
#define SX_STATUS_FLAG_EDGE_WIFI_UP       0x04u
#define SX_STATUS_FLAG_EVENT_QUEUE_NONEMPTY 0x08u
#define SX_STATUS_FLAG_MASK               0x0Fu

typedef int (*sx_outbound_hmac_sign_fn)(
    void *context,
    const uint8_t key[SX_DEVICE_KEY_SIZE],
    const uint8_t *authenticated_bytes,
    size_t authenticated_length,
    uint8_t tag_out[SX_ENVELOPE_TAG_SIZE]);

typedef bool (*sx_outbound_message_id_fn)(void *context,
                                          uint8_t message_id[SX_SIZE_MESSAGE_ID]);

typedef enum {
    SX_OUTBOUND_OK = 0,
    SX_OUTBOUND_ERR_ARGUMENT,
    SX_OUTBOUND_ERR_NOT_READY,
    SX_OUTBOUND_ERR_STORAGE,
    SX_OUTBOUND_ERR_SEQUENCE_EXHAUSTED,
    SX_OUTBOUND_ERR_KEY_UNAVAILABLE,
    SX_OUTBOUND_ERR_MESSAGE_ID,
    SX_OUTBOUND_ERR_SIGN,
    SX_OUTBOUND_ERR_BUFFER_TOO_SMALL,
    SX_OUTBOUND_ERR_INVALID_FIELDS
} sx_outbound_error_t;

typedef struct {
    uint8_t correlation_message_id[SX_SIZE_MESSAGE_ID];
    uint64_t correlation_sequence;
    uint16_t operation_code;
    uint16_t result_code;
    uint8_t execution_state; /* 0 rejected, 1 completed, 2 indeterminate */
    uint32_t active_policy_version;
    uint8_t output_state; /* 0 OFF, 1 ON, 255 UNKNOWN */
    uint16_t output_level_permille; /* 0..1000, or 65535 UNKNOWN */
} sx_outbound_ack_t;

typedef struct {
    uint16_t event_code;
    uint8_t severity; /* 0 INFO, 1 WARNING, 2 SECURITY, 3 ERROR */
    uint8_t related_message_id[SX_SIZE_MESSAGE_ID]; /* all zero if not related */
    uint32_t active_policy_version;
    uint8_t output_state;
    uint16_t output_level_permille;
} sx_outbound_event_t;

typedef struct {
    uint8_t fw_major;
    uint8_t fw_minor;
    uint8_t fw_patch;
    uint8_t flags; /* SX_STATUS_FLAG_* */
    uint32_t active_policy_version;
    uint64_t last_rx_sequence;
    uint32_t uptime_seconds;
    uint8_t output_state;
    uint16_t output_level_permille;
    uint32_t accepted_count;
    uint32_t rejected_count;
} sx_outbound_status_t;

typedef struct {
    uint8_t device_id[SX_SIZE_DEVICE_ID];
    uint8_t key_id;
    sx_sequence_store_t sequence_store; /* Must be bound to the OUTBOUND journal. */
    sx_key_provider_t key_provider;
    sx_outbound_hmac_sign_fn sign;
    void *sign_context;
    sx_outbound_message_id_fn generate_message_id;
    void *message_id_context;
    uint64_t high_water_mark;
    bool ready;
} sx_outbound_t;

/*
 * Initializes the STM32 -> Edge sequence stream. The caller must pass the
 * persistent OUTBOUND sequence store, not the inbound replay-guard store.
 * The UUID callback must return a unique RFC-4122-compatible 128-bit ID.
 */
bool sx_outbound_init(
    sx_outbound_t *outbound,
    const uint8_t device_id[SX_SIZE_DEVICE_ID],
    uint8_t key_id,
    const sx_sequence_store_t *outbound_sequence_store,
    const sx_key_provider_t *key_provider,
    sx_outbound_hmac_sign_fn sign,
    void *sign_context,
    sx_outbound_message_id_fn generate_message_id,
    void *message_id_context);

bool sx_outbound_build_ack(sx_outbound_t *outbound,
                           const sx_outbound_ack_t *ack,
                           uint8_t *envelope_out, size_t envelope_capacity,
                           size_t *envelope_length,
                           sx_outbound_error_t *error);

bool sx_outbound_build_event(sx_outbound_t *outbound,
                             const sx_outbound_event_t *event,
                             uint8_t *envelope_out, size_t envelope_capacity,
                             size_t *envelope_length,
                             sx_outbound_error_t *error);

bool sx_outbound_build_status(sx_outbound_t *outbound,
                              const sx_outbound_status_t *status,
                              uint8_t *envelope_out, size_t envelope_capacity,
                              size_t *envelope_length,
                              sx_outbound_error_t *error);

uint64_t sx_outbound_high_water(const sx_outbound_t *outbound);

/* Convert App Core's authenticated result into the normative ACK payload model. */
bool sx_outbound_ack_from_app_result(const sx_app_result_t *result,
                                     sx_outbound_ack_t *ack);

/* Convert App Core event data into the normative EVENT payload model. */
bool sx_outbound_event_from_app_event(const sx_app_event_t *app_event,
                                      sx_outbound_event_t *event);

/* Build the STATUS payload model from a consistent App Core snapshot. */
bool sx_outbound_status_from_app_core(const sx_app_core_t *app,
                                      uint8_t fw_major, uint8_t fw_minor,
                                      uint8_t fw_patch, uint32_t uptime_seconds,
                                      bool uart_link_up, bool event_queue_nonempty,
                                      sx_outbound_status_t *status);

#endif /* SX_OUTBOUND_H */
