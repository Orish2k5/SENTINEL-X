#ifndef SX_STM32_ADAPTER_H
#define SX_STM32_ADAPTER_H

#include "stm32f4xx_hal.h"
#include "sx_app_core.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Call immediately after HAL_Init(), before MX_GPIO_Init(). */
void SX_STM32_ForceOutputOffEarly(void);
/* Call after MX_GPIO_Init() and MX_TIM3_Init(); starts PWM at 0 permille. */
HAL_StatusTypeDef SX_STM32_InitOutputSafe(void);
/* Bind this interface into sx_app_core_init(). */
void SX_STM32_GetOutputInterface(sx_output_interface_t *output);
/* Start interrupt-driven USART1 RX and initialise the foreground TX queue. */
HAL_StatusTypeDef SX_STM32_StartUartRx(void);

/* Call these from HAL_UART_RxCpltCallback / HAL_UART_ErrorCallback. */
void SX_STM32_UartRxCompleteCallback(UART_HandleTypeDef *huart);
void SX_STM32_UartErrorCallback(UART_HandleTypeDef *huart);

/* App Core result callback; always invoked in foreground, never from an ISR. */
typedef void (*sx_stm32_app_result_callback_t)(
    void *context, const sx_app_result_t *result);
void SX_STM32_SetAppResultCallback(sx_stm32_app_result_callback_t callback,
                                   void *context);

/*
 * Outbound UART transport. Enqueue accepts a complete authenticated EnvelopeV1;
 * the adapter wraps it in AUTH_ENVELOPE UART framing and transmits with IT.
 * Queue inspection and service calls are foreground-only.
 */
bool SX_STM32_UartTxReady(void);
bool SX_STM32_UartTxCanAccept(void);
bool SX_STM32_UartTxEnqueueEnvelope(const uint8_t *envelope,
                                    size_t envelope_length);
void SX_STM32_UartTxProcess(void);
void SX_STM32_UartTxCompleteCallback(UART_HandleTypeDef *huart);
bool SX_STM32_UartTxBusy(void);
uint8_t SX_STM32_UartTxQueueCount(void);
uint32_t SX_STM32_UartTxCompletedCount(void);
uint32_t SX_STM32_UartTxFailureCount(void);

/* Call repeatedly from the foreground main loop, never from an ISR. */
void SX_STM32_Process(sx_app_core_t *app, uint32_t now_ms);

#endif /* SX_STM32_ADAPTER_H */
