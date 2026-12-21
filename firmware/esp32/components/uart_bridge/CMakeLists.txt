idf_component_register(
    SRCS
        "Src/sx_uart_frame.c"
        "Src/sx_bridge_core.c"
        "Src/sx_uart_board_config.c"
        "Src/sx_uart_driver_espidf.c"
    INCLUDE_DIRS "Inc"
    REQUIRES driver esp_timer
)
