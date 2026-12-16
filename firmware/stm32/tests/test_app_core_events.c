#include "sx_app_core.h"
#include "sx_event_queue.h"

#include <stdio.h>
#include <string.h>

static unsigned int checks;
static unsigned int failures;
static uint64_t stored_sequence;
static bool verify_hmac = true;

#define CHECK(condition, message) do { \
    checks++; \
    if (condition) { printf("[PASS] %s\n", message); } \
    else { failures++; printf("[FAIL] %s\n", message); } \
} while (0)

static bool seq_load(void *context, uint64_t *value)
{
    (void)context;
    if (value == NULL) return false;
    *value = stored_sequence;
    return true;
}

static bool seq_commit(void *context, uint64_t value)
{
    (void)context;
    if (value <= stored_sequence) return false;
    stored_sequence = value;
    return true;
}

static bool key_get(void *context, uint8_t key_id, uint8_t out[SX_DEVICE_KEY_SIZE])
{
    size_t i;
    (void)context;
    if ((key_id != 1u) || (out == NULL)) return false;
    for (i = 0u; i < SX_DEVICE_KEY_SIZE; ++i) out[i] = (uint8_t)i;
    return true;
}

static int hmac_verify(void *context, const uint8_t key[SX_DEVICE_KEY_SIZE],
                       const uint8_t *data, size_t length, const uint8_t tag[32])
{
    (void)context; (void)key; (void)data; (void)length; (void)tag;
    return verify_hmac ? 1 : 0;
}

static bool output_off(void *context)
{
    (void)context;
    return true;
}

static bool output_level(void *context, uint16_t level)
{
    (void)context;
    return level <= 1000u;
}

static void event_sink(void *context, const sx_app_event_t *event)
{
    sx_event_queue_t *queue = (sx_event_queue_t *)context;
    (void)sx_event_queue_push(queue, event);
}

static void write_u16_be(uint8_t *p, uint16_t value)
{
    p[0] = (uint8_t)(value >> 8);
    p[1] = (uint8_t)value;
}

static void write_u64_be(uint8_t *p, uint64_t value)
{
    uint8_t i;
    for (i = 0u; i < 8u; ++i) p[i] = (uint8_t)(value >> (56u - 8u * i));
}

static void make_command(uint8_t *frame, uint64_t sequence, uint8_t id_suffix)
{
    uint8_t device_id[SX_SIZE_DEVICE_ID];
    size_t i;
    (void)memset(frame, 0, SX_ENVELOPE_HEADER_SIZE + 2u + SX_ENVELOPE_TAG_SIZE);
    sx_device_id_make(device_id, "SX-001");
    frame[SX_OFF_MAGIC] = SX_ENVELOPE_MAGIC_0;
    frame[SX_OFF_MAGIC + 1u] = SX_ENVELOPE_MAGIC_1;
    frame[SX_OFF_PROTOCOL_VERSION] = SX_PROTOCOL_VERSION;
    frame[SX_OFF_MESSAGE_TYPE] = SX_MSG_CMD;
    (void)memcpy(&frame[SX_OFF_DEVICE_ID], device_id, sizeof(device_id));
    frame[SX_OFF_KEY_ID] = 1u;
    write_u64_be(&frame[SX_OFF_SEQUENCE], sequence);
    for (i = 0u; i < SX_SIZE_MESSAGE_ID; ++i) {
        frame[SX_OFF_MESSAGE_ID + i] = (uint8_t)(id_suffix + i);
    }
    frame[SX_OFF_MESSAGE_ID + 6u] = 0x40u;
    frame[SX_OFF_MESSAGE_ID + 8u] = 0x80u;
    write_u16_be(&frame[SX_OFF_OPERATION_CODE], SX_OP_SET_OUTPUT);
    write_u16_be(&frame[SX_OFF_PAYLOAD_LEN], 2u);
    frame[SX_OFF_PAYLOAD] = 1u;
    frame[SX_OFF_PAYLOAD + 1u] = 1u;
}

int main(void)
{
    sx_app_core_t app;
    sx_event_queue_t queue;
    sx_sequence_store_t sequence_store = {NULL, seq_load, seq_commit};
    sx_key_provider_t key_provider = {NULL, key_get};
    sx_crypto_provider_t crypto_provider = {NULL, hmac_verify};
    sx_output_interface_t output = {NULL, output_off, output_level};
    uint8_t device_id[SX_SIZE_DEVICE_ID];
    uint8_t link_payload[7] = {1u, 1u, 0u, 0u, 0u, 0u, 0u};
    uint8_t frame[SX_ENVELOPE_HEADER_SIZE + 2u + SX_ENVELOPE_TAG_SIZE];
    sx_app_result_t result;
    sx_app_event_t event;

    stored_sequence = 0u;
    sx_device_id_make(device_id, "SX-001");
    sx_event_queue_init(&queue);

    CHECK(sx_app_core_init(&app, device_id, &sequence_store, &key_provider,
                           &crypto_provider, NULL, NULL, NULL, &output),
          "App Core initializes with test sequence/key/crypto providers");
    sx_app_core_set_event_sink(&app, event_sink, &queue);
    sx_app_process_link_status(&app, link_payload, 100u);
    CHECK(app.link_online, "Valid link status marks Edge link online");

    make_command(frame, 1u, 0x20u);
    verify_hmac = true;
    result = sx_app_process_envelope(&app, frame, sizeof(frame), 110u);
    CHECK(result.result_code == SX_APP_RESULT_SAFE_MODE,
          "Authenticated actuation command is denied when no policy is installed");
    CHECK(result.ack_required, "Authenticated schema-valid command requests an ACK");
    CHECK(result.correlation_sequence == 1u, "ACK metadata carries inbound sequence");
    CHECK(result.operation_code == SX_OP_SET_OUTPUT, "ACK metadata carries operation code");
    CHECK(memcmp(result.correlation_message_id, &frame[SX_OFF_MESSAGE_ID],
                 SX_SIZE_MESSAGE_ID) == 0,
          "ACK metadata preserves request message ID");
    CHECK(stored_sequence == 1u, "Authenticated schema-valid command consumes inbound sequence");

    CHECK(sx_event_queue_peek(&queue, &event), "Safe-mode event is queued");
    CHECK(event.event_code == SX_APP_EVENT_SAFE_MODE_ENTERED,
          "Safe-mode result maps to SAFE_MODE_ENTERED event");
    CHECK(event.severity == 3u, "SAFE_MODE_ENTERED uses ERROR severity");
    CHECK(memcmp(event.related_message_id, &frame[SX_OFF_MESSAGE_ID],
                 SX_SIZE_MESSAGE_ID) == 0,
          "Authenticated security event contains related request ID");

    make_command(frame, 2u, 0x30u);
    verify_hmac = true;
    result = sx_app_process_envelope(&app, frame, sizeof(frame), 115u);
    CHECK(result.result_code == SX_APP_RESULT_SAFE_MODE,
          "A subsequent command remains denied while the policy is absent");
    CHECK(sx_event_queue_count(&queue) == 1u,
          "SAFE_MODE_ENTERED is emitted only once per safe-mode episode");
    CHECK(stored_sequence == 2u,
          "The subsequent authenticated command consumes its own sequence");

    make_command(frame, 3u, 0x40u);
    verify_hmac = false;
    result = sx_app_process_envelope(&app, frame, sizeof(frame), 120u);
    CHECK(result.result_code == SX_APP_RESULT_HMAC_INVALID,
          "Invalid HMAC is rejected by App Core");
    CHECK(!result.ack_required, "Unauthenticated message does not request an ACK");
    CHECK(stored_sequence == 2u, "Invalid HMAC does not consume inbound sequence");

    CHECK(sx_event_queue_count(&queue) == 2u,
          "Both App Core events are delivered to the bounded event queue");
    CHECK(sx_event_queue_pop(&queue, &event) &&
          event.event_code == SX_APP_EVENT_SAFE_MODE_ENTERED,
          "Event queue preserves first event order");
    CHECK(sx_event_queue_pop(&queue, &event) &&
          event.event_code == SX_APP_EVENT_AUTH_FAILURE,
          "HMAC failure maps to AUTH_FAILURE event");
    CHECK(event.severity == 2u, "AUTH_FAILURE uses SECURITY severity");
    {
        uint8_t zero_id[SX_SIZE_MESSAGE_ID] = {0};
        CHECK(memcmp(event.related_message_id, zero_id, sizeof(zero_id)) == 0,
              "Unauthenticated event does not trust attacker-supplied message ID");
    }

    printf("\nApp Core event checks: %u\nFailures: %u\n", checks, failures);
    return failures == 0u ? 0 : 1;
}
