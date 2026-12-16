#include "sx_uart_tx_queue.h"

#include <string.h>

void sx_uart_tx_queue_init(sx_uart_tx_queue_t *queue)
{
    if (queue != NULL) {
        (void)memset(queue, 0, sizeof(*queue));
    }
}

bool sx_uart_tx_queue_push(sx_uart_tx_queue_t *queue,
                           const uint8_t *frame, size_t frame_length)
{
    if ((queue == NULL) || (frame == NULL) ||
        (frame_length == 0u) || (frame_length > SX_UART_MAX_FRAME_SIZE) ||
        (queue->count > SX_UART_TX_QUEUE_CAPACITY) ||
        (queue->count == SX_UART_TX_QUEUE_CAPACITY)) {
        return false;
    }

    (void)memcpy(queue->frames[queue->head], frame, frame_length);
    queue->lengths[queue->head] = (uint16_t)frame_length;
    queue->head = (uint8_t)((queue->head + 1u) % SX_UART_TX_QUEUE_CAPACITY);
    queue->count++;
    return true;
}

bool sx_uart_tx_queue_peek(const sx_uart_tx_queue_t *queue,
                           const uint8_t **frame, uint16_t *frame_length)
{
    if ((queue == NULL) || (frame == NULL) || (frame_length == NULL) ||
        (queue->count == 0u) || (queue->count > SX_UART_TX_QUEUE_CAPACITY)) {
        return false;
    }

    *frame = queue->frames[queue->tail];
    *frame_length = queue->lengths[queue->tail];
    return true;
}

bool sx_uart_tx_queue_pop(sx_uart_tx_queue_t *queue)
{
    if ((queue == NULL) || (queue->count == 0u) ||
        (queue->count > SX_UART_TX_QUEUE_CAPACITY)) {
        return false;
    }

    (void)memset(queue->frames[queue->tail], 0,
                 sizeof(queue->frames[queue->tail]));
    queue->lengths[queue->tail] = 0u;
    queue->tail = (uint8_t)((queue->tail + 1u) % SX_UART_TX_QUEUE_CAPACITY);
    queue->count--;
    return true;
}

uint8_t sx_uart_tx_queue_count(const sx_uart_tx_queue_t *queue)
{
    if ((queue == NULL) || (queue->count > SX_UART_TX_QUEUE_CAPACITY)) {
        return 0u;
    }
    return queue->count;
}

bool sx_uart_tx_queue_is_full(const sx_uart_tx_queue_t *queue)
{
    return (queue != NULL) &&
           (queue->count == SX_UART_TX_QUEUE_CAPACITY);
}

bool sx_uart_tx_queue_is_empty(const sx_uart_tx_queue_t *queue)
{
    return sx_uart_tx_queue_count(queue) == 0u;
}
