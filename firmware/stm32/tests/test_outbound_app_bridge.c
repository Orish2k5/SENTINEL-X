#include "sx_outbound.h"

#include <stdio.h>
#include <string.h>

static unsigned int checks;
static unsigned int failures;

#define CHECK(condition, message) do { \
    checks++; \
    if (condition) { printf("[PASS] %s\n", message); } \
    else { failures++; printf("[FAIL] %s\n", message); } \
} while (0)

int main(void)
{
    sx_app_result_t result;
    sx_outbound_ack_t ack;
    sx_app_core_t app;
    sx_outbound_status_t status;
    sx_app_event_t app_event;
    sx_outbound_event_t outbound_event;

    (void)memset(&result, 0, sizeof(result));
    result.ack_required = true;
    result.correlation_sequence = 0x0102030405060708ULL;
    result.operation_code = SX_OP_SET_LEVEL;
    result.result_code = SX_APP_RESULT_RATE_LIMITED;
    result.execution_state = 0u;
    result.active_policy_version = 7u;
    result.output_state = 1u;
    result.output_level_permille = 250u;
    result.correlation_message_id[6] = 0x40u;
    result.correlation_message_id[8] = 0x80u;

    CHECK(sx_outbound_ack_from_app_result(&result, &ack),
          "App Core result converts to outbound ACK payload fields");
    CHECK(ack.correlation_sequence == result.correlation_sequence,
          "ACK bridge preserves request sequence");
    CHECK(ack.operation_code == SX_OP_SET_LEVEL,
          "ACK bridge echoes request operation code");
    CHECK(ack.result_code == (uint16_t)SX_APP_RESULT_RATE_LIMITED,
          "ACK bridge maps result code");
    CHECK(ack.active_policy_version == 7u,
          "ACK bridge carries active policy version");

    result.ack_required = false;
    CHECK(!sx_outbound_ack_from_app_result(&result, &ack),
          "Unauthenticated/replayed result cannot be converted to ACK");

    (void)memset(&app_event, 0, sizeof(app_event));
    app_event.event_code = SX_APP_EVENT_AUTH_FAILURE;
    app_event.severity = 2u;
    app_event.related_message_id[6] = 0x40u;
    app_event.related_message_id[8] = 0x80u;
    app_event.active_policy_version = 9u;
    app_event.output_state = 255u;
    app_event.output_level_permille = 65535u;
    CHECK(sx_outbound_event_from_app_event(&app_event, &outbound_event),
          "App Core event converts to outbound EVENT payload fields");
    CHECK(outbound_event.event_code == SX_APP_EVENT_AUTH_FAILURE &&
          outbound_event.severity == 2u,
          "EVENT bridge preserves event code and severity");
    CHECK(memcmp(outbound_event.related_message_id, app_event.related_message_id,
                 SX_SIZE_MESSAGE_ID) == 0,
          "EVENT bridge preserves related message ID");
    CHECK(outbound_event.output_state == 255u &&
          outbound_event.output_level_permille == 65535u,
          "EVENT bridge preserves UNKNOWN output state tuple");

    (void)memset(&app, 0, sizeof(app));
    app.policy_valid = true;
    app.active_policy.version = 12u;
    app.storage_ready = true;
    app.replay_guard.ready = true;
    app.replay_guard.high_water_mark = 99u;
    app.link_seen = true;
    app.link_online = true;
    app.output_state = 1u;
    app.output_level_permille = 500u;
    app.accepted_count = 123u;
    app.rejected_count = 4u;

    CHECK(sx_outbound_status_from_app_core(&app, 1u, 2u, 3u, 456u,
                                           true, false, &status),
          "App Core snapshot converts to STATUS fields");
    CHECK(status.active_policy_version == 12u,
          "STATUS carries active policy version");
    CHECK(status.last_rx_sequence == 99u,
          "STATUS carries inbound high-water sequence");
    CHECK(status.uptime_seconds == 456u,
          "STATUS carries uptime in seconds");
    CHECK((status.flags & SX_STATUS_FLAG_UART_LINK_UP) != 0u,
          "STATUS sets UART_LINK_UP when caller reports transport ready");
    CHECK((status.flags & SX_STATUS_FLAG_EDGE_WIFI_UP) != 0u,
          "STATUS sets EDGE_WIFI_UP from the most recent link status");
    CHECK((status.flags & SX_STATUS_FLAG_SAFE_MODE) == 0u,
          "STATUS does not report SAFE_MODE when policy/storage are ready");
    CHECK(status.accepted_count == 123u && status.rejected_count == 4u,
          "STATUS preserves App Core counters");

    app.policy_valid = false;
    CHECK(sx_outbound_status_from_app_core(&app, 1u, 2u, 3u, 457u,
                                           false, true, &status),
          "STATUS conversion succeeds in safe mode");
    CHECK((status.flags & SX_STATUS_FLAG_SAFE_MODE) != 0u,
          "STATUS sets SAFE_MODE when no active policy is installed");
    CHECK((status.flags & SX_STATUS_FLAG_EVENT_QUEUE_NONEMPTY) != 0u,
          "STATUS reflects a nonempty event queue");

    printf("\nOutbound/App Core bridge checks: %u\nFailures: %u\n", checks, failures);
    return failures == 0u ? 0 : 1;
}
