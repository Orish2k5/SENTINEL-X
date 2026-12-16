#ifndef SX_EVENT_QUEUE_H
#define SX_EVENT_QUEUE_H

#include <stdbool.h>
#include <stdint.h>

#include "sx_app_core.h"

/* Bounded foreground queue. It is intentionally not accessed from an ISR. */
#define SX_EVENT_QUEUE_CAPACITY 8u

typedef struct {
    sx_app_event_t items[SX_EVENT_QUEUE_CAPACITY];
    uint8_t count;
    uint32_t dropped_event_count;
} sx_event_queue_t;

void sx_event_queue_init(sx_event_queue_t *queue);

/*
 * Returns true when the event is retained. On overflow, INFO/WARNING events
 * never displace SECURITY/ERROR events. A more severe event may evict the
 * oldest less-severe event. Every rejected/evicted event increments the
 * saturating dropped_event_count. Queue overflow never changes App Core policy.
 */
bool sx_event_queue_push(sx_event_queue_t *queue, const sx_app_event_t *event);

/* Peek does not remove. Remove only after the transport layer accepts/sends it. */
bool sx_event_queue_peek(const sx_event_queue_t *queue, sx_app_event_t *event_out);
bool sx_event_queue_pop(sx_event_queue_t *queue, sx_app_event_t *event_out);

uint8_t sx_event_queue_count(const sx_event_queue_t *queue);
bool sx_event_queue_is_empty(const sx_event_queue_t *queue);
uint32_t sx_event_queue_dropped_count(const sx_event_queue_t *queue);

#endif /* SX_EVENT_QUEUE_H */
