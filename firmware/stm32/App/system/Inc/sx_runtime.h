#ifndef SX_RUNTIME_H
#define SX_RUNTIME_H

#include <stdbool.h>
#include <stdint.h>

#include "sx_app_core.h"

typedef enum {
    SX_RUNTIME_OK = 0,
    SX_RUNTIME_ERR_EARLY_SAFE_NOT_CALLED,
    SX_RUNTIME_ERR_OUTPUT_INIT,
    SX_RUNTIME_ERR_EEPROM_PROBE,
    SX_RUNTIME_ERR_SEQUENCE_STORE_UNPROVISIONED_OR_INVALID,
    SX_RUNTIME_ERR_UART_RX_START
} sx_runtime_status_t;

/*
 * Call immediately after HAL_Init(), before SystemClock_Config()/MX_GPIO_Init().
 * This preloads the TB6612 control pins to a safe LOW state.
 */
void SX_Runtime_EarlySafeInit(void);

/*
 * Call only after MX_GPIO_Init(), MX_TIM3_Init(), MX_USART1_UART_Init(),
 * and MX_I2C1_Init() have completed successfully.
 * Does NOT provision a blank EEPROM and does NOT install a device HMAC key.
 */
sx_runtime_status_t SX_Runtime_Init(void);

/* Call continuously from the foreground while-loop. */
void SX_Runtime_Process(void);

/* Force motor/output to the safe state. Safe to call after a runtime error. */
void SX_Runtime_ForceSafe(void);

bool SX_Runtime_IsReady(void);
sx_runtime_status_t SX_Runtime_GetStatus(void);
bool SX_Runtime_EventPeek(sx_app_event_t *event_out);
bool SX_Runtime_EventPop(sx_app_event_t *event_out);
uint8_t SX_Runtime_EventCount(void);
uint32_t SX_Runtime_DroppedEventCount(void);

#endif /* SX_RUNTIME_H */
