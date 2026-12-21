#include "sx_bridge_core.h"
#include "sx_uart_frame.h"

#include <stdio.h>
#include <string.h>

static unsigned int g_tests;
static unsigned int g_failures;

#define CHECK(expr) do { \
    ++g_tests; \
    if (!(expr)) { \
        ++g_failures; \
        (void)printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #expr); \
    } \
} while (0)

static void make_envelope(uint8_t *out, size_t *length, uint8_t type,
                          uint16_t payload_len)
{
    size_t i;
    if ((out == NULL) || (length == NULL)) return;
    out[0] = SX_ENVELOPE_MAGIC_0;
    out[1] = SX_ENVELOPE_MAGIC_1;
    out[2] = SX_ENVELOPE_VERSION_1;
    out[3] = type;
    for (i = 4u; i < SX_ENVELOPE_HEADER_SIZE; ++i) out[i] = (uint8_t)i;
    out[47] = (uint8_t)(payload_len >> 8);
    out[48] = (uint8_t)payload_len;
    for (i = 0u; i < payload_len; ++i) out[SX_ENVELOPE_HEADER_SIZE + i] = (uint8_t)(i ^ 0x5Au);
    for (i = 0u; i < SX_ENVELOPE_HMAC_SIZE; ++i) {
        out[SX_ENVELOPE_HEADER_SIZE + payload_len + i] = (uint8_t)(0xA0u + i);
    }
    *length = SX_ENVELOPE_HEADER_SIZE + payload_len + SX_ENVELOPE_HMAC_SIZE;
}

static void test_crc_vector(void)
{
    static const uint8_t check[] = "123456789";
    CHECK(sx_crc16_ccitt_false(check, 9u) == 0x29B1u);
    CHECK(sx_crc16_ccitt_false(NULL, 0u) == 0xFFFFu);
    CHECK(sx_crc16_ccitt_false(NULL, 1u) == 0u);
}

static void test_frame_round_trip(void)
{
    uint8_t envelope[SX_ENVELOPE_MAX_SIZE];
    uint8_t wire[SX_UART_FRAME_MAX_SIZE];
    size_t envelope_len = 0u;
    size_t wire_len = 0u;
    size_t i;
    sx_uart_parser_t parser;
    sx_uart_frame_t parsed;
    sx_uart_parse_result_t result = SX_UART_PARSE_NONE;

    make_envelope(envelope, &envelope_len, SX_MSG_TYPE_ACK, 34u);
    CHECK(envelope_len == 115u);
    CHECK(sx_uart_frame_encode(SX_UART_FRAME_AUTH_ENVELOPE,
                               envelope, (uint16_t)envelope_len,
                               wire, sizeof(wire), &wire_len));
    CHECK(wire_len == envelope_len + SX_UART_FRAME_OVERHEAD_SIZE);
    CHECK(wire[0] == SX_UART_SOF_0 && wire[1] == SX_UART_SOF_1);

    sx_uart_parser_init(&parser);
    memset(&parsed, 0, sizeof(parsed));
    for (i = 0u; i < wire_len; ++i) {
        result = sx_uart_parser_feed(&parser, wire[i], &parsed);
    }
    CHECK(result == SX_UART_PARSE_COMPLETE);
    CHECK(parsed.frame_type == SX_UART_FRAME_AUTH_ENVELOPE);
    CHECK(parsed.payload_len == envelope_len);
    CHECK(memcmp(parsed.payload, envelope, envelope_len) == 0);
    CHECK(!sx_uart_parser_is_active(&parser));

    make_envelope(envelope, &envelope_len, SX_MSG_TYPE_EVENT, 128u);
    CHECK(envelope_len == SX_ENVELOPE_MAX_SIZE);
    CHECK(sx_uart_frame_encode(SX_UART_FRAME_AUTH_ENVELOPE,
                               envelope, (uint16_t)envelope_len,
                               wire, sizeof(wire), &wire_len));
    CHECK(wire_len == SX_UART_FRAME_MAX_SIZE);
    sx_uart_parser_init(&parser);
    for (i = 0u; i < wire_len; ++i) {
        result = sx_uart_parser_feed(&parser, wire[i], &parsed);
    }
    CHECK(result == SX_UART_PARSE_COMPLETE);
    CHECK(parsed.payload_len == SX_ENVELOPE_MAX_SIZE);
    CHECK(memcmp(parsed.payload, envelope, envelope_len) == 0);
}

static void test_invalid_frames(void)
{
    uint8_t payload[SX_ENVELOPE_MAX_SIZE] = {0};
    uint8_t wire[SX_UART_FRAME_MAX_SIZE];
    size_t wire_len = 123u;
    sx_uart_parser_t parser;
    sx_uart_frame_t parsed;
    sx_uart_parse_result_t result = SX_UART_PARSE_NONE;
    size_t i;

    CHECK(!sx_uart_frame_encode(SX_UART_FRAME_AUTH_ENVELOPE,
                                payload, 80u, wire, sizeof(wire), &wire_len));
    CHECK(wire_len == 0u);
    CHECK(!sx_uart_frame_encode(SX_UART_FRAME_AUTH_ENVELOPE,
                                payload, 210u, wire, sizeof(wire), &wire_len));
    CHECK(!sx_uart_frame_encode(SX_UART_FRAME_LINK_STATUS,
                                payload, 6u, wire, sizeof(wire), &wire_len));
    CHECK(!sx_uart_frame_encode(0x7Fu, payload, 7u,
                                wire, sizeof(wire), &wire_len));

    CHECK(sx_uart_frame_encode(SX_UART_FRAME_LINK_STATUS, payload, 7u,
                               wire, sizeof(wire), &wire_len));
    wire[5] ^= 0x01u; /* Corrupt payload after CRC generation. */
    sx_uart_parser_init(&parser);
    for (i = 0u; i < wire_len; ++i) {
        result = sx_uart_parser_feed(&parser, wire[i], &parsed);
    }
    CHECK(result == SX_UART_PARSE_ERROR);
    CHECK(parser.error_count == 1u);
}

static void test_envelope_validation_and_direction(void)
{
    uint8_t envelope[SX_ENVELOPE_MAX_SIZE];
    uint8_t type = 0u;
    size_t length = 0u;

    make_envelope(envelope, &length, SX_MSG_TYPE_ACK, 34u);
    {
        uint8_t expected_id[16];
        CHECK(sx_bridge_make_device_id(expected_id, "SX-001"));
        (void)memcpy(&envelope[4], expected_id, sizeof(expected_id));
        CHECK(sx_bridge_envelope_matches_device(envelope, length, expected_id));
        expected_id[0] = (uint8_t)'Q';
        CHECK(!sx_bridge_envelope_matches_device(envelope, length, expected_id));
        CHECK(!sx_bridge_make_device_id(expected_id, "sx-001"));
        CHECK(!sx_bridge_make_device_id(expected_id, "ABCDEFGHIJKLMNOPQ"));
        CHECK(!sx_bridge_make_device_id(expected_id, "BAD ID"));
        CHECK(!sx_bridge_make_device_id(expected_id, ""));
    }
    CHECK(sx_bridge_validate_envelope(envelope, length, &type));
    CHECK(type == SX_MSG_TYPE_ACK);
    CHECK(sx_bridge_classify_uplink(envelope, length) == SX_BRIDGE_UPLINK_ACK);
    CHECK(!sx_bridge_is_allowed_downlink(envelope, length));

    make_envelope(envelope, &length, SX_MSG_TYPE_EVENT, 24u);
    CHECK(sx_bridge_classify_uplink(envelope, length) == SX_BRIDGE_UPLINK_EVENT);
    make_envelope(envelope, &length, SX_MSG_TYPE_STATUS, 31u);
    CHECK(sx_bridge_classify_uplink(envelope, length) == SX_BRIDGE_UPLINK_STATUS);
    make_envelope(envelope, &length, SX_MSG_TYPE_CMD, 2u);
    CHECK(sx_bridge_classify_uplink(envelope, length) == SX_BRIDGE_UPLINK_REJECT);
    CHECK(sx_bridge_is_allowed_downlink(envelope, length));
    make_envelope(envelope, &length, SX_MSG_TYPE_POLICY_UPDATE, 15u);
    CHECK(sx_bridge_is_allowed_downlink(envelope, length));
    CHECK(sx_bridge_classify_uplink(envelope, length) == SX_BRIDGE_UPLINK_REJECT);

    make_envelope(envelope, &length, SX_MSG_TYPE_ACK, 34u);
    CHECK(!sx_bridge_validate_envelope(envelope, length - 1u, NULL));
    envelope[0] = 0x00u;
    CHECK(!sx_bridge_validate_envelope(envelope, length, NULL));
    make_envelope(envelope, &length, SX_MSG_TYPE_ACK, 34u);
    envelope[2] = 0x02u;
    CHECK(!sx_bridge_validate_envelope(envelope, length, NULL));
    make_envelope(envelope, &length, SX_MSG_TYPE_ACK, 34u);
    envelope[47] = 0x00u;
    envelope[48] = 0x81u; /* Greater than the 128-byte payload limit. */
    CHECK(!sx_bridge_validate_envelope(envelope, length, NULL));
}

static void test_link_status(void)
{
    uint8_t status[SX_LINK_STATUS_PAYLOAD_SIZE];
    uint8_t wire[SX_UART_FRAME_MAX_SIZE];
    size_t wire_len = 0u;
    size_t i;
    sx_uart_parser_t parser;
    sx_uart_frame_t parsed;
    sx_uart_parse_result_t result = SX_UART_PARSE_NONE;

    sx_bridge_build_link_status_payload(true, false, 0x12345678u, status);
    CHECK(status[0] == 1u);
    CHECK(status[1] == 0u);
    CHECK(status[2] == 0u);
    CHECK(status[3] == 0x12u && status[4] == 0x34u &&
          status[5] == 0x56u && status[6] == 0x78u);

    CHECK(sx_uart_frame_encode(SX_UART_FRAME_LINK_STATUS, status,
                               SX_LINK_STATUS_PAYLOAD_SIZE,
                               wire, sizeof(wire), &wire_len));
    sx_uart_parser_init(&parser);
    for (i = 0u; i < wire_len; ++i) {
        result = sx_uart_parser_feed(&parser, wire[i], &parsed);
    }
    CHECK(result == SX_UART_PARSE_COMPLETE);
    CHECK(parsed.frame_type == SX_UART_FRAME_LINK_STATUS);
    CHECK(parsed.payload_len == SX_LINK_STATUS_PAYLOAD_SIZE);
    CHECK(memcmp(parsed.payload, status, sizeof(status)) == 0);
}

int main(void)
{
    test_crc_vector();
    test_frame_round_trip();
    test_invalid_frames();
    test_envelope_validation_and_direction();
    test_link_status();

    (void)printf("UART Bridge Core: %u checks, %u failures\n",
                 g_tests, g_failures);
    return (g_failures == 0u) ? 0 : 1;
}
