#include "sx_outbound.h"

#include <stdio.h>
#include <string.h>

static unsigned int checks;
static unsigned int failures;

#define CHECK(condition, description)                  \
    do {                                               \
        checks++;                                      \
        if (!(condition)) {                            \
            failures++;                                \
            printf("[FAIL] %s\n", description);       \
        } else {                                       \
            printf("[PASS] %s\n", description);       \
        }                                              \
    } while (0)

typedef struct {
    uint64_t high_water;
    bool load_ok;
    bool commit_ok;
    unsigned int commits;
} test_sequence_store_t;

typedef struct {
    unsigned int calls;
    bool valid;
} test_id_context_t;

static const uint8_t test_key[SX_DEVICE_KEY_SIZE] = {
    0x00u, 0x01u, 0x02u, 0x03u, 0x04u, 0x05u, 0x06u, 0x07u,
    0x08u, 0x09u, 0x0Au, 0x0Bu, 0x0Cu, 0x0Du, 0x0Eu, 0x0Fu,
    0x10u, 0x11u, 0x12u, 0x13u, 0x14u, 0x15u, 0x16u, 0x17u,
    0x18u, 0x19u, 0x1Au, 0x1Bu, 0x1Cu, 0x1Du, 0x1Eu, 0x1Fu
};

static bool sequence_load(void *context, uint64_t *value)
{
    test_sequence_store_t *store = (test_sequence_store_t *)context;
    if ((store == NULL) || (value == NULL) || !store->load_ok) return false;
    *value = store->high_water;
    return true;
}

static bool sequence_commit(void *context, uint64_t value)
{
    test_sequence_store_t *store = (test_sequence_store_t *)context;
    if ((store == NULL) || !store->commit_ok || (value <= store->high_water)) return false;
    store->high_water = value;
    store->commits++;
    return true;
}

static bool key_get(void *context, uint8_t key_id, uint8_t key_out[SX_DEVICE_KEY_SIZE])
{
    (void)context;
    if ((key_out == NULL) || (key_id != 1u)) return false;
    (void)memcpy(key_out, test_key, sizeof(test_key));
    return true;
}

/* Deterministic test-only signer; it verifies builder wiring, not HMAC security. */
static int mock_sign(void *context, const uint8_t key[SX_DEVICE_KEY_SIZE],
                     const uint8_t *data, size_t length,
                     uint8_t tag[SX_ENVELOPE_TAG_SIZE])
{
    size_t i;
    uint8_t accumulator = 0u;
    (void)context;
    if ((key == NULL) || (data == NULL) || (tag == NULL) || (length == 0u)) return 0;
    for (i = 0u; i < length; ++i) accumulator = (uint8_t)(accumulator + data[i]);
    for (i = 0u; i < SX_ENVELOPE_TAG_SIZE; ++i) {
        tag[i] = (uint8_t)(accumulator ^ key[i] ^ (uint8_t)i);
    }
    return 1;
}

static bool make_uuid(void *context, uint8_t id[SX_SIZE_MESSAGE_ID])
{
    test_id_context_t *state = (test_id_context_t *)context;
    size_t i;
    if ((state == NULL) || (id == NULL)) return false;
    for (i = 0u; i < SX_SIZE_MESSAGE_ID; ++i) id[i] = (uint8_t)(i + 1u + state->calls);
    id[6] = (uint8_t)((id[6] & 0x0Fu) | 0x40u); /* UUID version 4 */
    id[8] = (uint8_t)((id[8] & 0x3Fu) | 0x80u); /* RFC variant */
    state->calls++;
    return state->valid;
}

static uint64_t read_u64_be(const uint8_t *p)
{
    uint64_t value = 0u;
    unsigned int i;
    for (i = 0u; i < 8u; ++i) value = (value << 8) | p[i];
    return value;
}

static uint32_t read_u32_be(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) | p[3];
}

static uint16_t read_u16_be(const uint8_t *p)
{
    return (uint16_t)(((uint16_t)p[0] << 8) | p[1]);
}

static int setup_outbound(sx_outbound_t *outbound, test_sequence_store_t *store,
                          test_id_context_t *ids)
{
    uint8_t device_id[SX_SIZE_DEVICE_ID];
    sx_sequence_store_t sequence_store;
    sx_key_provider_t key_provider;
    sx_device_id_make(device_id, "SX-001");
    sequence_store.context = store;
    sequence_store.load = sequence_load;
    sequence_store.commit = sequence_commit;
    key_provider.context = NULL;
    key_provider.get_key = key_get;
    return sx_outbound_init(outbound, device_id, 1u, &sequence_store,
                            &key_provider, mock_sign, NULL,
                            make_uuid, ids) ? 1 : 0;
}

int main(void)
{
    sx_outbound_t outbound;
    test_sequence_store_t store = {40u, true, true, 0u};
    test_id_context_t ids = {0u, true};
    sx_outbound_error_t error = SX_OUTBOUND_OK;
    uint8_t envelope[SX_ENVELOPE_MAX_SIZE];
    size_t length = 0u;
    sx_outbound_ack_t ack;
    sx_outbound_event_t event;
    sx_outbound_status_t status;

    CHECK(setup_outbound(&outbound, &store, &ids),
          "Outbound context loads persistent outbound sequence");
    CHECK(sx_outbound_high_water(&outbound) == 40u,
          "Initial outbound high-water mark is restored");

    (void)memset(&ack, 0, sizeof(ack));
    for (size_t i = 0u; i < sizeof(ack.correlation_message_id); ++i)
        ack.correlation_message_id[i] = (uint8_t)(i + 1u);
    ack.correlation_message_id[6] =
        (uint8_t)((ack.correlation_message_id[6] & 0x0Fu) | 0x40u);
    ack.correlation_message_id[8] =
        (uint8_t)((ack.correlation_message_id[8] & 0x3Fu) | 0x80u);
    ack.correlation_sequence = UINT64_C(0x0102030405060708);
    ack.operation_code = SX_OP_SET_LEVEL;
    ack.result_code = SX_RESULT_SUCCESS;
    ack.execution_state = 1u;
    ack.active_policy_version = 7u;
    ack.output_state = 1u;
    ack.output_level_permille = 650u;

    CHECK(sx_outbound_build_ack(&outbound, &ack, envelope, sizeof(envelope),
                                &length, &error),
          "ACK EnvelopeV1 is built and signed");
    CHECK(length == (SX_ENVELOPE_HEADER_SIZE + SX_OUTBOUND_ACK_PAYLOAD_SIZE + SX_ENVELOPE_TAG_SIZE),
          "ACK envelope has exact contract length");
    CHECK((envelope[SX_OFF_MESSAGE_TYPE] == SX_MSG_ACK) &&
          (read_u16_be(&envelope[SX_OFF_OPERATION_CODE]) == SX_OP_SET_LEVEL),
          "ACK message type and operation code are correct");
    CHECK(read_u64_be(&envelope[SX_OFF_SEQUENCE]) == 41u,
          "ACK uses independent outbound sequence");
    CHECK((read_u64_be(&envelope[SX_OFF_PAYLOAD + 16u]) == ack.correlation_sequence) &&
          (memcmp(&envelope[SX_OFF_PAYLOAD], ack.correlation_message_id,
                  SX_SIZE_MESSAGE_ID) == 0) &&
          (read_u16_be(&envelope[SX_OFF_PAYLOAD + 24u]) == SX_RESULT_SUCCESS) &&
          (envelope[SX_OFF_PAYLOAD + 26u] == 1u) &&
          (read_u32_be(&envelope[SX_OFF_PAYLOAD + 27u]) == 7u) &&
          (envelope[SX_OFF_PAYLOAD + 31u] == 1u) &&
          (read_u16_be(&envelope[SX_OFF_PAYLOAD + 32u]) == 650u),
          "ACK payload fields match the 34-byte schema");
    CHECK((store.high_water == 41u) && (store.commits == 1u),
          "Outbound sequence is committed before returning the envelope");

    (void)memset(&event, 0, sizeof(event));
    event.event_code = SX_EVENT_AUTH_FAILURE;
    event.severity = 2u;
    event.active_policy_version = 7u;
    event.output_state = 0u;
    event.output_level_permille = 0u;
    CHECK(sx_outbound_build_event(&outbound, &event, envelope, sizeof(envelope),
                                  &length, &error),
          "EVENT EnvelopeV1 is built and signed");
    CHECK((length == (SX_ENVELOPE_HEADER_SIZE + SX_OUTBOUND_EVENT_PAYLOAD_SIZE + SX_ENVELOPE_TAG_SIZE)) &&
          (envelope[SX_OFF_MESSAGE_TYPE] == SX_MSG_EVENT) &&
          (read_u16_be(&envelope[SX_OFF_OPERATION_CODE]) == SX_EVENT_AUTH_FAILURE) &&
          (envelope[SX_OFF_PAYLOAD] == 2u),
          "EVENT uses the 24-byte payload and event code");
    CHECK(read_u64_be(&envelope[SX_OFF_SEQUENCE]) == 42u,
          "EVENT increments the same persistent outbound stream");

    (void)memset(&status, 0, sizeof(status));
    status.fw_major = 1u;
    status.fw_minor = 0u;
    status.fw_patch = 0u;
    status.flags = SX_STATUS_FLAG_UART_LINK_UP | SX_STATUS_FLAG_EDGE_WIFI_UP;
    status.active_policy_version = 7u;
    status.last_rx_sequence = UINT64_C(0x0102030405060708);
    status.uptime_seconds = 1234u;
    status.output_state = 0u;
    status.output_level_permille = 0u;
    status.accepted_count = 12u;
    status.rejected_count = 3u;
    CHECK(sx_outbound_build_status(&outbound, &status, envelope, sizeof(envelope),
                                   &length, &error),
          "STATUS EnvelopeV1 is built and signed");
    CHECK((length == (SX_ENVELOPE_HEADER_SIZE + SX_OUTBOUND_STATUS_PAYLOAD_SIZE + SX_ENVELOPE_TAG_SIZE)) &&
          (envelope[SX_OFF_MESSAGE_TYPE] == SX_MSG_STATUS) &&
          (read_u16_be(&envelope[SX_OFF_OPERATION_CODE]) == 0u),
          "STATUS uses the 31-byte payload and operation code zero");
    CHECK((read_u32_be(&envelope[SX_OFF_PAYLOAD + 4u]) == 7u) &&
          (read_u64_be(&envelope[SX_OFF_PAYLOAD + 8u]) == status.last_rx_sequence) &&
          (read_u32_be(&envelope[SX_OFF_PAYLOAD + 16u]) == 1234u) &&
          (read_u32_be(&envelope[SX_OFF_PAYLOAD + 23u]) == 12u) &&
          (read_u32_be(&envelope[SX_OFF_PAYLOAD + 27u]) == 3u),
          "STATUS fields are encoded in big-endian order");

    event.severity = 4u;
    length = 999u;
    CHECK(!sx_outbound_build_event(&outbound, &event, envelope, sizeof(envelope),
                                   &length, &error) &&
          (error == SX_OUTBOUND_ERR_INVALID_FIELDS) && (length == 0u),
          "Invalid EVENT severity is rejected without output");

    store.commit_ok = false;
    length = 999u;
    CHECK(!sx_outbound_build_status(&outbound, &status, envelope, sizeof(envelope),
                                    &length, &error) &&
          (error == SX_OUTBOUND_ERR_STORAGE) && (length == 0u) &&
          (sx_outbound_high_water(&outbound) == 43u),
          "Storage commit failure prevents envelope publication");
    store.commit_ok = true;

    ids.valid = false;
    length = 999u;
    CHECK(!sx_outbound_build_status(&outbound, &status, envelope, sizeof(envelope),
                                    &length, &error) &&
          (error == SX_OUTBOUND_ERR_MESSAGE_ID) && (length == 0u),
          "Invalid message UUID is rejected");

    ids.valid = true;
    store.high_water = UINT64_MAX;
    {
        sx_outbound_t exhausted;
        CHECK(setup_outbound(&exhausted, &store, &ids),
              "Sequence exhaustion context initializes from persistent state");
        length = 999u;
        CHECK(!sx_outbound_build_status(&exhausted, &status, envelope, sizeof(envelope),
                                        &length, &error) &&
              (error == SX_OUTBOUND_ERR_SEQUENCE_EXHAUSTED) && (length == 0u),
              "Outbound sequence overflow fails closed");
    }

    printf("\nOutbound message checks: %u\n", checks);
    printf("Failures: %u\n", failures);
    return failures == 0u ? 0 : 1;
}
