#ifndef SX_UART_DRIVER_H
#define SX_UART_DRIVER_H

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>

#include "esp_err.h"
#include "driver/gpio.h"
#include "sx_bridge_core.h"

#ifdef __cplusplus
extern "C" {
#endif

#define SX_UART_DRIVER_BAUD_RATE       115200
#define SX_UART_DRIVER_TX_QUEUE_DEPTH  8u
#define SX_UART_DRIVER_RX_BUFFER_SIZE  1024
#define SX_UART_DRIVER_TX_BUFFER_SIZE  1024
#define SX_UART_DRIVER_EVENT_QUEUE_LEN 20
#define SX_UART_DRIVER_MAX_FRAME_SIZE  216u

typedef struct {
    gpio_num_t tx_gpio_num;
    gpio_num_t rx_gpio_num;
    const char *device_id; /* e.g. "SX-001"; never a secret. */
} sx_uart_driver_config_t;

/*
 * Called in the UART RX task after frame CRC, Envelope structure, direction,
 * and Device ID checks. The payload pointer is transient; copy it before
 * returning if it must outlive the callback. Keep this callback non-blocking.
 */
typedef void (*sx_uart_uplink_callback_t)(
    sx_bridge_uplink_route_t route,
    const uint8_t *envelope,
    size_t envelope_length,
    void *context);

typedef struct {
    uint32_t rx_bytes;
    uint32_t rx_frames;
    uint32_t rx_rejected_frames;
    uint32_t rx_parser_errors;
    uint32_t rx_overflows;
    uint32_t tx_frames;
    uint32_t tx_failures;
    uint32_t tx_queue_drops;
} sx_uart_driver_stats_t;

/* Initialise UART1 (115200, 8N1) and its RX/event/TX resources. */
esp_err_t sx_uart_driver_init(const sx_uart_driver_config_t *config,
                              sx_uart_uplink_callback_t uplink_callback,
                              void *callback_context);

/* Start RX, TX and LINK_STATUS heartbeat FreeRTOS tasks. */
esp_err_t sx_uart_driver_start(void);

/* Queue an Edge->STM32 CMD or POLICY_UPDATE EnvelopeV1 as AUTH_ENVELOPE. */
esp_err_t sx_uart_driver_send_downlink(const uint8_t *envelope,
                                       size_t envelope_length);

/* Set Wi-Fi/MQTT liveness; state changes trigger an immediate LINK_STATUS. */
void sx_uart_driver_set_network_state(bool wifi_online, bool mqtt_online);

/* Obtain a consistent snapshot of non-secret transport counters. */
void sx_uart_driver_get_stats(sx_uart_driver_stats_t *out_stats);

#ifdef __cplusplus
}
#endif

#endif /* SX_UART_DRIVER_H */
