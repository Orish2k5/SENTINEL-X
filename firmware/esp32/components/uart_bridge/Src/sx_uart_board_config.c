#include "sx_uart_board_config.h"

bool sx_n16r8_gpio_is_available(int gpio_num)
{
    if (gpio_num < 0 || gpio_num > 48) {
        return false;
    }

    /* GPIO22..GPIO25 are not implemented on ESP32-S3. */
    if (gpio_num >= 22 && gpio_num <= 25) {
        return false;
    }

    /* N16R8 octal Flash/PSRAM interface pins: do not use externally. */
    if (gpio_num >= 26 && gpio_num <= 37) {
        return false;
    }

    /* Strapping pins; avoid loading them from external circuits. */
    if (gpio_num == 0 || gpio_num == 3 || gpio_num == 45 || gpio_num == 46) {
        return false;
    }

    /* Native USB D-/D+ and the default USB-to-UART console. */
    if (gpio_num == 19 || gpio_num == 20 ||
        gpio_num == 43 || gpio_num == 44) {
        return false;
    }

    return true;
}

bool sx_n16r8_uart_pair_is_available(int tx_gpio_num, int rx_gpio_num)
{
    if (tx_gpio_num == rx_gpio_num) {
        return false;
    }
    return sx_n16r8_gpio_is_available(tx_gpio_num) &&
           sx_n16r8_gpio_is_available(rx_gpio_num);
}
