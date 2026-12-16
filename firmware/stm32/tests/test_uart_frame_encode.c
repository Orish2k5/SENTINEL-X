#include "sx_uart_frame.h"

#include <stdio.h>
#include <string.h>

static unsigned int checks;
static unsigned int failures;

#define CHECK(expr, label) do { \
    checks++; \
    if (expr) printf("[PASS] %s\n", label); \
    else { failures++; printf("[FAIL] %s\n", label); } \
} while (0)

int main(void)
{
    static const uint8_t crc_text[] = "123456789";
    uint8_t payload[81];
    uint8_t wire[SX_UART_MAX_FRAME_SIZE];
    uint8_t too_small[16];
    size_t wire_length = 0u;
    sx_uart_parser_t parser;
    sx_uart_frame_t parsed;
    sx_uart_parse_result_t result = SX_UART_PARSE_NONE;
    size_t i;

    for (i = 0u; i < sizeof(payload); ++i) {
        payload[i] = (uint8_t)(i ^ 0x5Au);
    }

    CHECK(sx_crc16_ccitt_false(crc_text, sizeof(crc_text) - 1u) == 0x29B1u,
          "CRC-16/CCITT-FALSE standard check vector matches 0x29B1");

    CHECK(sx_uart_frame_encode(SX_UART_FRAME_AUTH_ENVELOPE,
                               payload, sizeof(payload),
                               wire, sizeof(wire), &wire_length),
          "AUTH_ENVELOPE frame encodes successfully");
    CHECK(wire_length == (SX_UART_FRAME_OVERHEAD_SIZE + sizeof(payload)),
          "Encoded frame length includes 7-byte framing overhead");
    CHECK((wire[0] == SX_UART_SOF_0) && (wire[1] == SX_UART_SOF_1) &&
          (wire[2] == SX_UART_FRAME_AUTH_ENVELOPE) &&
          (wire[3] == 0u) && (wire[4] == sizeof(payload)),
          "SOF, frame type and big-endian payload length are correct");

    sx_uart_parser_init(&parser);
    for (i = 0u; i < wire_length; ++i) {
        result = sx_uart_parser_feed(&parser, wire[i], &parsed);
    }
    CHECK(result == SX_UART_PARSE_COMPLETE,
          "Existing RX parser accepts the encoded TX frame");
    CHECK((parsed.frame_type == SX_UART_FRAME_AUTH_ENVELOPE) &&
          (parsed.payload_len == sizeof(payload)) &&
          (memcmp(parsed.payload, payload, sizeof(payload)) == 0),
          "Parser round-trip recovers identical envelope bytes");

    wire_length = 99u;
    CHECK(!sx_uart_frame_encode(SX_UART_FRAME_AUTH_ENVELOPE,
                                payload, sizeof(payload),
                                too_small, sizeof(too_small), &wire_length) &&
          (wire_length == 0u),
          "Insufficient output capacity is rejected and length is reset");
    CHECK(!sx_uart_frame_encode(0x7Fu, payload, sizeof(payload),
                                wire, sizeof(wire), &wire_length),
          "Unsupported frame type is rejected");
    CHECK(!sx_uart_frame_encode(SX_UART_FRAME_AUTH_ENVELOPE,
                                payload, 80u, wire, sizeof(wire), &wire_length),
          "AUTH_ENVELOPE shorter than protocol minimum is rejected");
    CHECK(!sx_uart_frame_encode(SX_UART_FRAME_LINK_STATUS,
                                payload, 6u, wire, sizeof(wire), &wire_length),
          "LINK_STATUS with non-seven-byte payload is rejected");
    CHECK(sx_uart_frame_encode(SX_UART_FRAME_LINK_STATUS,
                               payload, 7u, wire, sizeof(wire), &wire_length) &&
          (wire_length == 14u),
          "Seven-byte LINK_STATUS frame remains encodable");

    printf("\nUART frame encode checks: %u\nFailures: %u\n",
           checks, failures);
    return failures == 0u ? 0 : 1;
}
