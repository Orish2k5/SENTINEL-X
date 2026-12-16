#ifndef SX_UART_TX_QUEUE_H
#define SX_UART_TX_QUEUE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "sentinel_x_protocol_v1.h"

#define SX_UART_TX_QUEUE_CAPACITY 4u

typedef struct {
    uint8_t frames[SX_UART_TX_QUEUE_CAPACITY][SX_UART_MAX_FRAME_SIZE];
    uint16_t lengths[SX_UART_TX_QUEUE_CAPACITY];
    uint8_t head;
    uint8_t tail;
    uint8_t count;
} sx_uart_tx_queue_t;

/* Foreground-only queue. ISR callbacks must only signal completion/error flags. */
void sx_uart_tx_queue_init(sx_uart_tx_queue_t *queue);
bool sx_uart_tx_queue_push(sx_uart_tx_queue_t *queue,
                           const uint8_t *frame, size_t frame_length);
bool sx_uart_tx_queue_peek(const sx_uart_tx_queue_t *queue,
                           const uint8_t **frame, uint16_t *frame_length);
bool sx_uart_tx_queue_pop(sx_uart_tx_queue_t *queue);
uint8_t sx_uart_tx_queue_count(const sx_uart_tx_queue_t *queue);
bool sx_uart_tx_queue_is_full(const sx_uart_tx_queue_t *queue);
bool sx_uart_tx_queue_is_empty(const sx_uart_tx_queue_t *queue);

#endif /* SX_UART_TX_QUEUE_H */
