#include "sx_event_queue.h"

#include <string.h>

static void sx_event_queue_increment_dropped(sx_event_queue_t *queue)
{
    if (queue->dropped_event_count != UINT32_MAX) {
        queue->dropped_event_count++;
    }
}

static bool sx_event_valid(const sx_app_event_t *event)
{
    if ((event == NULL) || (event->severity > 3u)) {
        return false;
    }
    if ((event->event_code < SX_APP_EVENT_AUTH_FAILURE) ||
        (event->event_code > SX_APP_EVENT_SAFE_MODE_ENTERED)) {
        return false;
    }
    if ((event->output_state != 0u) && (event->output_state != 1u) &&
        (event->output_state != 255u)) {
        return false;
    }
    if (event->output_state == 255u) {
        return event->output_level_permille == 65535u;
    }
    return event->output_level_permille <= 1000u;
}

static void sx_event_queue_remove_at(sx_event_queue_t *queue, uint8_t index)
{
    uint8_t i;
    if ((queue == NULL) || (index >= queue->count)) {
        return;
    }
    for (i = index; (uint8_t)(i + 1u) < queue->count; ++i) {
        queue->items[i] = queue->items[i + 1u];
    }
    queue->count--;
    (void)memset(&queue->items[queue->count], 0, sizeof(queue->items[0]));
}

void sx_event_queue_init(sx_event_queue_t *queue)
{
    if (queue != NULL) {
        (void)memset(queue, 0, sizeof(*queue));
    }
}

bool sx_event_queue_push(sx_event_queue_t *queue, const sx_app_event_t *event)
{
    uint8_t i;
    uint8_t eviction_index = SX_EVENT_QUEUE_CAPACITY;
    uint8_t lowest_severity = 4u;

    if ((queue == NULL) || !sx_event_valid(event) ||
        (queue->count > SX_EVENT_QUEUE_CAPACITY)) {
        return false;
    }

    if (queue->count >= SX_EVENT_QUEUE_CAPACITY) {
        /*
         * Only a strictly more severe event can evict an existing event.
         * Select the oldest event at the lowest severity below the newcomer.
         */
        for (i = 0u; i < queue->count; ++i) {
            uint8_t severity = queue->items[i].severity;
            if ((severity < event->severity) && (severity < lowest_severity)) {
                lowest_severity = severity;
                eviction_index = i;
            }
        }
        if (eviction_index >= SX_EVENT_QUEUE_CAPACITY) {
            sx_event_queue_increment_dropped(queue);
            return false;
        }
        sx_event_queue_remove_at(queue, eviction_index);
        sx_event_queue_increment_dropped(queue);
    }

    queue->items[queue->count] = *event;
    queue->count++;
    return true;
}

bool sx_event_queue_peek(const sx_event_queue_t *queue, sx_app_event_t *event_out)
{
    if ((queue == NULL) || (event_out == NULL) || (queue->count == 0u) ||
        (queue->count > SX_EVENT_QUEUE_CAPACITY)) {
        return false;
    }
    *event_out = queue->items[0];
    return true;
}

bool sx_event_queue_pop(sx_event_queue_t *queue, sx_app_event_t *event_out)
{
    if ((queue == NULL) || (event_out == NULL) || (queue->count == 0u) ||
        (queue->count > SX_EVENT_QUEUE_CAPACITY)) {
        return false;
    }
    *event_out = queue->items[0];
    sx_event_queue_remove_at(queue, 0u);
    return true;
}

uint8_t sx_event_queue_count(const sx_event_queue_t *queue)
{
    if ((queue == NULL) || (queue->count > SX_EVENT_QUEUE_CAPACITY)) {
        return 0u;
    }
    return queue->count;
}

bool sx_event_queue_is_empty(const sx_event_queue_t *queue)
{
    return sx_event_queue_count(queue) == 0u;
}

uint32_t sx_event_queue_dropped_count(const sx_event_queue_t *queue)
{
    return queue != NULL ? queue->dropped_event_count : 0u;
}
