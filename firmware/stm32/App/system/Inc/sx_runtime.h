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
    SX_RUNTIME_ERR_UART_RX_START,
    SX_RUNTIME_ERR_OUTBOUND_INIT
} sx_runtime_status_t;

/*
 * Call immediately after HAL_Init(), before SystemClock_Config()/MX_GPIO_Init().
 * This keeps the existing board output in its safe state.
 */
void SX_Runtime_EarlySafeInit(void);

/*
 * Call only after MX_GPIO_Init(), MX_TIM3_Init(), MX_USART1_UART_Init(),
 * and MX_I2C1_Init() have completed successfully. EEPROM must already be
 * commissioned with both inbound and outbound sequence journals.
 */
sx_runtime_status_t SX_Runtime_Init(void);

/* Call continuously from the foreground while-loop. */
void SX_Runtime_Process(void);

/* Force the existing board output to the safe state. */
void SX_Runtime_ForceSafe(void);

bool SX_Runtime_IsReady(void);
sx_runtime_status_t SX_Runtime_GetStatus(void);
bool SX_Runtime_EventPeek(sx_app_event_t *event_out);
bool SX_Runtime_EventPop(sx_app_event_t *event_out);
uint8_t SX_Runtime_EventCount(void);
uint32_t SX_Runtime_DroppedEventCount(void);
uint8_t SX_Runtime_PendingAckCount(void);
uint32_t SX_Runtime_DroppedAckCount(void);
uint32_t SX_Runtime_OutboundErrorCount(void);
bool SX_Runtime_OutboundFaulted(void);

#endif /* SX_RUNTIME_H */
