#include <inttypes.h>

#include "esp_err.h"
#include "esp_log.h"
#include "sx_uart_driver.h"

static const char *TAG = "sentinelx_main";

static void on_stm32_uplink(sx_bridge_uplink_route_t route,
                            const uint8_t *envelope,
                            size_t envelope_length,
                            void *context)
{
    const char *name = "UNKNOWN";
    (void)context;
    (void)envelope;

    switch (route) {
    case SX_BRIDGE_UPLINK_ACK: name = "ACK"; break;
    case SX_BRIDGE_UPLINK_EVENT: name = "EVENT"; break;
    case SX_BRIDGE_UPLINK_STATUS: name = "STATUS"; break;
    default: break;
    }

    /* GĐ8C will replace this bounded log callback with an MQTT publish queue. */
    ESP_LOGI(TAG, "STM32 uplink accepted: type=%s bytes=%u",
             name, (unsigned)envelope_length);
}

void app_main(void)
{
    const sx_uart_driver_config_t uart_config = {
        .tx_gpio_num = (gpio_num_t)CONFIG_SX_UART_TX_GPIO,
        .rx_gpio_num = (gpio_num_t)CONFIG_SX_UART_RX_GPIO,
        .device_id = CONFIG_SX_DEVICE_ID,
    };
    esp_err_t err;

    err = sx_uart_driver_init(&uart_config, on_stm32_uplink, NULL);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "UART bridge init failed: %s", esp_err_to_name(err));
        return;
    }

    err = sx_uart_driver_start();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "UART bridge start failed: %s", esp_err_to_name(err));
        return;
    }

    /* Wi-Fi and MQTT are added in GĐ8C. Until then both links report offline. */
    sx_uart_driver_set_network_state(false, false);
    ESP_LOGI(TAG, "SENTINEL-X ESP32-S3 UART bridge started (Wi-Fi/MQTT pending GĐ8C)");
}
