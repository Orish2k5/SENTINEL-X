#ifndef SX_UART_BOARD_CONFIG_H
#define SX_UART_BOARD_CONFIG_H

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ESP32-S3-WROOM-1-N16R8 / DevKitC-1-N16R8 baseline. */
#define SX_N16R8_DEFAULT_UART_TX_GPIO 17
#define SX_N16R8_DEFAULT_UART_RX_GPIO 18
#define SX_N16R8_DEFAULT_UART_BAUD    115200
#define SX_N16R8_DEFAULT_DEVICE_ID    "SX-001"

/*
 * Conservative external-GPIO check for an N16R8 board.
 * Rejects strapping pins, native USB, UART0 console pins, GPIO holes,
 * and GPIO26..37 reserved for octal flash/PSRAM on this module variant.
 * Board-level peripherals may impose additional restrictions.
 */
bool sx_n16r8_gpio_is_available(int gpio_num);
bool sx_n16r8_uart_pair_is_available(int tx_gpio_num, int rx_gpio_num);

#ifdef __cplusplus
}
#endif

#endif /* SX_UART_BOARD_CONFIG_H */
