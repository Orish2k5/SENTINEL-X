#include "sx_uart_driver.h"

#include <string.h>

#include "driver/uart.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"

#include "sx_uart_board_config.h"
#include "sx_uart_frame.h"

#define SX_UART_PORT              UART_NUM_1
#define SX_UART_RX_TASK_STACK     4096u
#define SX_UART_TX_TASK_STACK     3072u
#define SX_UART_LINK_TASK_STACK   2048u
#define SX_UART_RX_TASK_PRIORITY  12u
#define SX_UART_TX_TASK_PRIORITY  11u
#define SX_UART_LINK_TASK_PRIORITY 8u
#define SX_UART_TX_TIMEOUT_MS     500u
#define SX_UART_HEARTBEAT_MS      500u
#define SX_UART_RX_CHUNK_SIZE     128u

static const char *TAG = "sx_uart_bridge";

typedef struct {
    uint16_t length;
    uint8_t bytes[SX_UART_DRIVER_MAX_FRAME_SIZE];
} sx_uart_tx_item_t;

static QueueHandle_t s_uart_event_queue;
static QueueHandle_t s_tx_queue;
static TaskHandle_t s_rx_task;
static TaskHandle_t s_tx_task;
static TaskHandle_t s_link_task;
static sx_uart_parser_t s_parser;
static uint8_t s_expected_device_id[16];
static sx_uart_uplink_callback_t s_uplink_callback;
static void *s_callback_context;
static bool s_initialized;
static bool s_started;
static bool s_wifi_online;
static bool s_mqtt_online;
static portMUX_TYPE s_state_mux = portMUX_INITIALIZER_UNLOCKED;
static portMUX_TYPE s_stats_mux = portMUX_INITIALIZER_UNLOCKED;
static sx_uart_driver_stats_t s_stats;

static void stats_add(uint32_t *field, uint32_t amount)
{
    portENTER_CRITICAL(&s_stats_mux);
    *field += amount;
    portEXIT_CRITICAL(&s_stats_mux);
}

static esp_err_t enqueue_wire_frame(uint8_t frame_type,
                                    const uint8_t *payload,
                                    uint16_t payload_length)
{
    sx_uart_tx_item_t item;
    size_t encoded_length = 0u;

    if (s_tx_queue == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    if (!sx_uart_frame_encode(frame_type, payload, payload_length,
                              item.bytes, sizeof(item.bytes), &encoded_length)) {
        return ESP_ERR_INVALID_ARG;
    }
    if (encoded_length > UINT16_MAX) {
        return ESP_ERR_INVALID_SIZE;
    }

    item.length = (uint16_t)encoded_length;
    if (xQueueSend(s_tx_queue, &item, 0) != pdTRUE) {
        stats_add(&s_stats.tx_queue_drops, 1u);
        return ESP_ERR_TIMEOUT;
    }
    return ESP_OK;
}

static void dispatch_completed_frame(const sx_uart_frame_t *frame)
{
    sx_bridge_uplink_route_t route;

    if (frame == NULL) {
        return;
    }

    if (frame->frame_type != SX_UART_FRAME_AUTH_ENVELOPE) {
        stats_add(&s_stats.rx_rejected_frames, 1u);
        return;
    }

    route = sx_bridge_classify_uplink(frame->payload, frame->payload_len);
    if (route == SX_BRIDGE_UPLINK_REJECT ||
        !sx_bridge_envelope_matches_device(frame->payload,
                                           frame->payload_len,
                                           s_expected_device_id)) {
        stats_add(&s_stats.rx_rejected_frames, 1u);
        return;
    }

    if (s_uplink_callback != NULL) {
        s_uplink_callback(route, frame->payload, frame->payload_len,
                          s_callback_context);
    }
}

static void consume_rx_bytes(const uint8_t *bytes, size_t length)
{
    size_t i;
    sx_uart_frame_t completed;

    for (i = 0u; i < length; ++i) {
        sx_uart_parse_result_t result =
            sx_uart_parser_feed(&s_parser, bytes[i], &completed);
        if (result == SX_UART_PARSE_ERROR) {
            stats_add(&s_stats.rx_parser_errors, 1u);
        } else if (result == SX_UART_PARSE_COMPLETE) {
            stats_add(&s_stats.rx_frames, 1u);
            dispatch_completed_frame(&completed);
        }
    }
}

static void recover_rx_stream(bool flush_hardware)
{
    sx_uart_parser_reset(&s_parser);
    stats_add(&s_stats.rx_overflows, 1u);
    if (flush_hardware) {
        (void)uart_flush_input(SX_UART_PORT);
        if (s_uart_event_queue != NULL) {
            (void)xQueueReset(s_uart_event_queue);
        }
    }
}

static void uart_rx_task(void *argument)
{
    uart_event_t event;
    uint8_t rx_buffer[SX_UART_RX_CHUNK_SIZE];
    (void)argument;

    for (;;) {
        if (xQueueReceive(s_uart_event_queue, &event, portMAX_DELAY) != pdTRUE) {
            continue;
        }

        switch (event.type) {
        case UART_DATA: {
            size_t remaining = event.size;
            while (remaining > 0u) {
                size_t request = remaining;
                int received;
                if (request > sizeof(rx_buffer)) {
                    request = sizeof(rx_buffer);
                }
                received = uart_read_bytes(SX_UART_PORT, rx_buffer,
                                           (uint32_t)request,
                                           pdMS_TO_TICKS(50));
                if (received <= 0) {
                    break;
                }
                stats_add(&s_stats.rx_bytes, (uint32_t)received);
                consume_rx_bytes(rx_buffer, (size_t)received);
                remaining -= (size_t)received;
            }
            break;
        }
        case UART_FIFO_OVF:
        case UART_BUFFER_FULL:
            ESP_LOGW(TAG, "UART RX overflow; discarding partial frame");
            recover_rx_stream(true);
            break;
        case UART_FRAME_ERR:
        case UART_PARITY_ERR:
        case UART_BREAK:
            ESP_LOGW(TAG, "UART line error (%d); resetting parser", (int)event.type);
            sx_uart_parser_reset(&s_parser);
            stats_add(&s_stats.rx_parser_errors, 1u);
            break;
        default:
            /* Other UART notifications do not carry application payload. */
            break;
        }
    }
}

static void uart_tx_task(void *argument)
{
    sx_uart_tx_item_t item;
    (void)argument;

    for (;;) {
        if (xQueueReceive(s_tx_queue, &item, portMAX_DELAY) != pdTRUE) {
            continue;
        }

        const int written = uart_write_bytes(SX_UART_PORT,
                                             (const char *)item.bytes,
                                             item.length);
        if (written != (int)item.length ||
            uart_wait_tx_done(SX_UART_PORT,
                              pdMS_TO_TICKS(SX_UART_TX_TIMEOUT_MS)) != ESP_OK) {
            ESP_LOGW(TAG, "UART TX failed/timeout (written=%d expected=%u)",
                     written, (unsigned)item.length);
            stats_add(&s_stats.tx_failures, 1u);
            continue;
        }
        stats_add(&s_stats.tx_frames, 1u);
    }
}

static void link_status_task(void *argument)
{
    bool wifi_online;
    bool mqtt_online;
    uint8_t payload[SX_LINK_STATUS_PAYLOAD_SIZE];
    (void)argument;

    for (;;) {
        /* Wake immediately on a link-state transition, otherwise every 500 ms. */
        (void)ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(SX_UART_HEARTBEAT_MS));

        portENTER_CRITICAL(&s_state_mux);
        wifi_online = s_wifi_online;
        mqtt_online = s_mqtt_online;
        portEXIT_CRITICAL(&s_state_mux);

        sx_bridge_build_link_status_payload(
            wifi_online, mqtt_online,
            (uint32_t)(esp_timer_get_time() / 1000LL), payload);

        if (enqueue_wire_frame(SX_UART_FRAME_LINK_STATUS,
                               payload, sizeof(payload)) != ESP_OK) {
            ESP_LOGW(TAG, "LINK_STATUS enqueue failed; next heartbeat will retry");
        }
    }
}

esp_err_t sx_uart_driver_init(const sx_uart_driver_config_t *config,
                              sx_uart_uplink_callback_t uplink_callback,
                              void *callback_context)
{
    const uart_config_t uart_config = {
        .baud_rate = SX_UART_DRIVER_BAUD_RATE,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };
    esp_err_t err;

    if (s_initialized || config == NULL || config->device_id == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if (!sx_n16r8_uart_pair_is_available((int)config->tx_gpio_num,
                                         (int)config->rx_gpio_num)) {
        ESP_LOGE(TAG, "Unsafe/invalid UART GPIO pair TX=%d RX=%d",
                 (int)config->tx_gpio_num, (int)config->rx_gpio_num);
        return ESP_ERR_INVALID_ARG;
    }
    if (!sx_bridge_make_device_id(s_expected_device_id, config->device_id)) {
        return ESP_ERR_INVALID_ARG;
    }

    err = uart_param_config(SX_UART_PORT, &uart_config);
    if (err != ESP_OK) return err;

    err = uart_set_pin(SX_UART_PORT,
                       (int)config->tx_gpio_num,
                       (int)config->rx_gpio_num,
                       UART_PIN_NO_CHANGE,
                       UART_PIN_NO_CHANGE);
    if (err != ESP_OK) return err;

    err = uart_driver_install(SX_UART_PORT,
                              SX_UART_DRIVER_RX_BUFFER_SIZE,
                              SX_UART_DRIVER_TX_BUFFER_SIZE,
                              SX_UART_DRIVER_EVENT_QUEUE_LEN,
                              &s_uart_event_queue, 0);
    if (err != ESP_OK) return err;

    s_tx_queue = xQueueCreate(SX_UART_DRIVER_TX_QUEUE_DEPTH,
                              sizeof(sx_uart_tx_item_t));
    if (s_tx_queue == NULL) {
        (void)uart_driver_delete(SX_UART_PORT);
        s_uart_event_queue = NULL;
        return ESP_ERR_NO_MEM;
    }

    (void)memset(&s_stats, 0, sizeof(s_stats));
    sx_uart_parser_init(&s_parser);
    s_uplink_callback = uplink_callback;
    s_callback_context = callback_context;
    s_initialized = true;

    ESP_LOGI(TAG, "UART1 ready: baud=%d TX=GPIO%d RX=GPIO%d device=%s",
             SX_UART_DRIVER_BAUD_RATE, (int)config->tx_gpio_num,
             (int)config->rx_gpio_num, config->device_id);
    return ESP_OK;
}

esp_err_t sx_uart_driver_start(void)
{
    if (!s_initialized || s_started) {
        return ESP_ERR_INVALID_STATE;
    }

    if (xTaskCreate(uart_tx_task, "sx_uart_tx", SX_UART_TX_TASK_STACK,
                    NULL, SX_UART_TX_TASK_PRIORITY, &s_tx_task) != pdPASS) {
        goto task_create_failed;
    }
    if (xTaskCreate(uart_rx_task, "sx_uart_rx", SX_UART_RX_TASK_STACK,
                    NULL, SX_UART_RX_TASK_PRIORITY, &s_rx_task) != pdPASS) {
        goto task_create_failed;
    }
    if (xTaskCreate(link_status_task, "sx_link_status", SX_UART_LINK_TASK_STACK,
                    NULL, SX_UART_LINK_TASK_PRIORITY, &s_link_task) != pdPASS) {
        goto task_create_failed;
    }

    s_started = true;
    xTaskNotifyGive(s_link_task); /* Send initial LINK_STATUS immediately. */
    return ESP_OK;

task_create_failed:
    if (s_link_task != NULL) { vTaskDelete(s_link_task); s_link_task = NULL; }
    if (s_rx_task != NULL) { vTaskDelete(s_rx_task); s_rx_task = NULL; }
    if (s_tx_task != NULL) { vTaskDelete(s_tx_task); s_tx_task = NULL; }
    return ESP_ERR_NO_MEM;
}

esp_err_t sx_uart_driver_send_downlink(const uint8_t *envelope,
                                       size_t envelope_length)
{
    if (!s_started || envelope == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    if (!sx_bridge_is_allowed_downlink(envelope, envelope_length) ||
        !sx_bridge_envelope_matches_device(envelope, envelope_length,
                                           s_expected_device_id)) {
        return ESP_ERR_INVALID_ARG;
    }

    return enqueue_wire_frame(SX_UART_FRAME_AUTH_ENVELOPE,
                              envelope, (uint16_t)envelope_length);
}

void sx_uart_driver_set_network_state(bool wifi_online, bool mqtt_online)
{
    bool changed;

    portENTER_CRITICAL(&s_state_mux);
    changed = (s_wifi_online != wifi_online) || (s_mqtt_online != mqtt_online);
    s_wifi_online = wifi_online;
    s_mqtt_online = mqtt_online;
    portEXIT_CRITICAL(&s_state_mux);

    if (changed && s_link_task != NULL) {
        xTaskNotifyGive(s_link_task);
    }
}

void sx_uart_driver_get_stats(sx_uart_driver_stats_t *out_stats)
{
    if (out_stats == NULL) return;
    portENTER_CRITICAL(&s_stats_mux);
    *out_stats = s_stats;
    portEXIT_CRITICAL(&s_stats_mux);
}
