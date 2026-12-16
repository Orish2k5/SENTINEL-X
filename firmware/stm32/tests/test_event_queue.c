#include "sx_event_queue.h"

#include <stdio.h>
#include <string.h>

static unsigned int checks;
static unsigned int failures;

#define CHECK(condition, message) do { \
    checks++; \
    if (condition) { printf("[PASS] %s\n", message); } \
    else { failures++; printf("[FAIL] %s\n", message); } \
} while (0)

static sx_app_event_t make_event(uint16_t code, uint8_t severity, uint8_t marker)
{
    sx_app_event_t event;
    (void)memset(&event, 0, sizeof(event));
    event.event_code = code;
    event.severity = severity;
    event.output_state = 0u;
    event.output_level_permille = 0u;
    event.related_message_id[15] = marker;
    return event;
}

int main(void)
{
    sx_event_queue_t queue;
    sx_app_event_t event;
    sx_app_event_t out;
    uint8_t i;

    sx_event_queue_init(&queue);
    CHECK(sx_event_queue_is_empty(&queue), "Fresh queue is empty");
    CHECK(sx_event_queue_count(&queue) == 0u, "Fresh queue count is zero");

    event = make_event(SX_APP_EVENT_POLICY_APPLIED, 0u, 1u);
    CHECK(sx_event_queue_push(&queue, &event), "INFO event is enqueued");
    event = make_event(SX_APP_EVENT_RATE_LIMIT, 1u, 2u);
    CHECK(sx_event_queue_push(&queue, &event), "WARNING event is enqueued");
    CHECK(sx_event_queue_peek(&queue, &out) && out.related_message_id[15] == 1u,
          "Peek returns the oldest event without removing it");
    CHECK(sx_event_queue_count(&queue) == 2u, "Peek does not change queue count");

    event = make_event(SX_APP_EVENT_AUTH_FAILURE, 2u, 3u);
    CHECK(sx_event_queue_push(&queue, &event), "SECURITY event is enqueued");
    CHECK(sx_event_queue_pop(&queue, &out) && out.related_message_id[15] == 1u,
          "Pop removes the FIFO head");
    CHECK(sx_event_queue_pop(&queue, &out) && out.related_message_id[15] == 2u,
          "FIFO order is preserved after pop");

    sx_event_queue_init(&queue);
    for (i = 0u; i < SX_EVENT_QUEUE_CAPACITY; ++i) {
        event = make_event(SX_APP_EVENT_POLICY_APPLIED, 0u, i);
        CHECK(sx_event_queue_push(&queue, &event), "Queue accepts event up to capacity");
    }
    CHECK(sx_event_queue_count(&queue) == SX_EVENT_QUEUE_CAPACITY,
          "Queue reaches configured capacity");

    event = make_event(SX_APP_EVENT_POLICY_APPLIED, 0u, 20u);
    CHECK(!sx_event_queue_push(&queue, &event),
          "INFO event cannot displace other INFO events when queue is full");
    CHECK(sx_event_queue_dropped_count(&queue) == 1u,
          "Rejected event increments dropped counter");

    event = make_event(SX_APP_EVENT_AUTH_FAILURE, 2u, 21u);
    CHECK(sx_event_queue_push(&queue, &event),
          "SECURITY event evicts an older lower-priority event");
    CHECK(sx_event_queue_dropped_count(&queue) == 2u,
          "Evicted event increments dropped counter");
    CHECK(sx_event_queue_pop(&queue, &out) && out.related_message_id[15] == 1u,
          "Priority eviction preserves FIFO order of remaining events");
    CHECK(sx_event_queue_count(&queue) == SX_EVENT_QUEUE_CAPACITY - 1u,
          "Pop reduces queue count");

    sx_event_queue_init(&queue);
    for (i = 0u; i < SX_EVENT_QUEUE_CAPACITY; ++i) {
        event = make_event(SX_APP_EVENT_AUTH_FAILURE, 2u, i);
        (void)sx_event_queue_push(&queue, &event);
    }
    event = make_event(SX_APP_EVENT_SAFE_MODE_ENTERED, 3u, 30u);
    CHECK(sx_event_queue_push(&queue, &event),
          "ERROR event may evict a SECURITY event when no lower class exists");
    CHECK(sx_event_queue_peek(&queue, &out) && out.related_message_id[15] == 1u,
          "ERROR priority eviction removes the oldest lower severity entry");

    event = make_event(SX_APP_EVENT_POLICY_APPLIED, 0u, 31u);
    event.event_code = 0x7777u;
    CHECK(!sx_event_queue_push(&queue, &event), "Unknown event code is rejected");
    event = make_event(SX_APP_EVENT_POLICY_APPLIED, 4u, 32u);
    CHECK(!sx_event_queue_push(&queue, &event), "Invalid severity is rejected");
    event = make_event(SX_APP_EVENT_POLICY_APPLIED, 0u, 33u);
    event.output_state = 255u;
    event.output_level_permille = 1u;
    CHECK(!sx_event_queue_push(&queue, &event), "Invalid UNKNOWN output tuple is rejected");
    CHECK(!sx_event_queue_pop(&queue, NULL), "NULL pop output is rejected");
    CHECK(!sx_event_queue_peek(NULL, &out), "NULL queue is rejected");

    printf("\nEvent Queue checks: %u\nFailures: %u\n", checks, failures);
    return failures == 0u ? 0 : 1;
}
