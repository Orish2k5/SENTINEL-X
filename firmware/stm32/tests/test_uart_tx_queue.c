#include "sx_uart_tx_queue.h"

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
    sx_uart_tx_queue_t queue;
    uint8_t frames[SX_UART_TX_QUEUE_CAPACITY + 1u][3];
    const uint8_t *view = NULL;
    uint16_t length = 0u;
    uint8_t i;

    sx_uart_tx_queue_init(&queue);
    for (i = 0u; i < SX_UART_TX_QUEUE_CAPACITY + 1u; ++i) {
        frames[i][0] = i;
        frames[i][1] = (uint8_t)(i + 1u);
        frames[i][2] = (uint8_t)(i + 2u);
    }

    CHECK(sx_uart_tx_queue_is_empty(&queue) &&
          (sx_uart_tx_queue_count(&queue) == 0u),
          "Queue starts empty");
    CHECK(sx_uart_tx_queue_push(&queue, frames[0], sizeof(frames[0])),
          "First frame is accepted");
    (void)memset(frames[0], 0xEE, sizeof(frames[0]));
    CHECK(sx_uart_tx_queue_peek(&queue, &view, &length) &&
          (length == 3u) && (view[0] == 0u) && (view[2] == 2u),
          "Queue owns a copy and peek does not remove it");

    for (i = 1u; i < SX_UART_TX_QUEUE_CAPACITY; ++i) {
        CHECK(sx_uart_tx_queue_push(&queue, frames[i], sizeof(frames[i])),
              "Additional frame fits until queue capacity");
    }
    CHECK(sx_uart_tx_queue_is_full(&queue), "Queue reports full at capacity");
    CHECK(!sx_uart_tx_queue_push(&queue, frames[SX_UART_TX_QUEUE_CAPACITY],
                                 sizeof(frames[0])),
          "Overflow frame is rejected without overwriting queued data");

    CHECK(sx_uart_tx_queue_pop(&queue), "Head frame can be removed after TX completion");
    CHECK(sx_uart_tx_queue_peek(&queue, &view, &length) &&
          (view[0] == 1u) && (length == 3u),
          "FIFO order is preserved");
    CHECK(sx_uart_tx_queue_count(&queue) == (SX_UART_TX_QUEUE_CAPACITY - 1u),
          "Queue count tracks pop correctly");
    CHECK(!sx_uart_tx_queue_push(&queue, frames[1], SX_UART_MAX_FRAME_SIZE + 1u),
          "Oversize frame is rejected");
    CHECK(!sx_uart_tx_queue_push(&queue, NULL, 3u), "NULL frame is rejected");

    while (sx_uart_tx_queue_pop(&queue)) {
        /* Drain all remaining items. */
    }
    CHECK(sx_uart_tx_queue_is_empty(&queue), "Queue drains to empty");
    CHECK(!sx_uart_tx_queue_peek(&queue, &view, &length),
          "Peeking an empty queue is rejected");

    printf("\nUART TX queue checks: %u\nFailures: %u\n",
           checks, failures);
    return failures == 0u ? 0 : 1;
}
