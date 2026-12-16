#include "sx_stm32_adapter.h"

#include "sx_board_config.h"
#include "sx_ring_buffer.h"
#include "sx_tb6612.h"
#include "sx_uart_frame.h"
#include "sx_uart_tx_queue.h"

extern UART_HandleTypeDef huart1;
extern TIM_HandleTypeDef htim3;

static uint8_t sx_uart_rx_byte;
static sx_byte_ring_t sx_uart_rx_ring;
static sx_uart_parser_t sx_uart_parser;
static sx_uart_tx_queue_t sx_uart_tx_queue;
static sx_tb6612_t sx_motor;
static bool sx_uart_adapter_initialized;
static bool sx_motor_adapter_initialized;
static bool sx_uart_tx_initialized;
static volatile bool sx_uart_tx_active;
static volatile bool sx_uart_tx_complete_pending;
static volatile bool sx_uart_tx_error_pending;
static volatile uint32_t sx_uart_tx_completed_count;
static volatile uint32_t sx_uart_tx_failure_count;
static volatile uint32_t sx_last_rx_byte_ms;
static sx_stm32_app_result_callback_t sx_app_result_callback;
static void *sx_app_result_callback_context;

static bool sx_motor_set_standby(void *context, bool enabled)
{
    (void)context;
    HAL_GPIO_WritePin(SX_TB6612_STBY_GPIO_PORT, SX_TB6612_STBY_GPIO_PIN,
                      enabled ? GPIO_PIN_SET : GPIO_PIN_RESET);
    return true;
}

static bool sx_motor_set_inputs(void *context, bool ain1, bool ain2)
{
    (void)context;
    HAL_GPIO_WritePin(SX_TB6612_AIN1_GPIO_PORT, SX_TB6612_AIN1_GPIO_PIN,
                      ain1 ? GPIO_PIN_SET : GPIO_PIN_RESET);
    HAL_GPIO_WritePin(SX_TB6612_AIN2_GPIO_PORT, SX_TB6612_AIN2_GPIO_PIN,
                      ain2 ? GPIO_PIN_SET : GPIO_PIN_RESET);
    return true;
}

static bool sx_motor_set_pwm(void *context, uint16_t level_permille)
{
    uint32_t arr;
    uint32_t compare;
    (void)context;

    if ((htim3.Instance == NULL) || (level_permille > 1000u)) return false;
    if (level_permille == 0u) {
        __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_3, 0u);
        return true;
    }

    arr = __HAL_TIM_GET_AUTORELOAD(&htim3);
    compare = (((arr + 1u) * (uint32_t)level_permille) + 500u) / 1000u;
    if (compare > 65535u) compare = 65535u;
    __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_3, compare);
    return true;
}

static bool sx_output_hal_off(void *context)
{
    (void)context;
    return sx_motor_adapter_initialized && sx_tb6612_force_off(&sx_motor);
}

static bool sx_output_hal_set_level(void *context, uint16_t level_permille)
{
    (void)context;
    return sx_motor_adapter_initialized &&
           sx_tb6612_set_forward_level(&sx_motor, level_permille);
}

void SX_STM32_ForceOutputOffEarly(void)
{
    GPIO_InitTypeDef gpio = {0};

    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_GPIOB_CLK_ENABLE();
    __HAL_RCC_GPIOC_CLK_ENABLE();

    /* Preload all TB6612 control pins low before changing pin modes. */
    HAL_GPIO_WritePin(SX_TB6612_AIN1_GPIO_PORT, SX_TB6612_AIN1_GPIO_PIN, GPIO_PIN_RESET);
    HAL_GPIO_WritePin(SX_TB6612_AIN2_GPIO_PORT, SX_TB6612_AIN2_GPIO_PIN, GPIO_PIN_RESET);
    HAL_GPIO_WritePin(SX_TB6612_STBY_GPIO_PORT, SX_TB6612_STBY_GPIO_PIN, GPIO_PIN_RESET);
    HAL_GPIO_WritePin(SX_TB6612_PWM_GPIO_PORT, SX_TB6612_PWM_GPIO_PIN, GPIO_PIN_RESET);

    gpio.Mode = GPIO_MODE_OUTPUT_PP;
    gpio.Pull = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_LOW;

    gpio.Pin = SX_TB6612_AIN1_GPIO_PIN | SX_TB6612_AIN2_GPIO_PIN;
    HAL_GPIO_Init(SX_TB6612_AIN1_GPIO_PORT, &gpio);
    gpio.Pin = SX_TB6612_STBY_GPIO_PIN;
    HAL_GPIO_Init(SX_TB6612_STBY_GPIO_PORT, &gpio);
    gpio.Pin = SX_TB6612_PWM_GPIO_PIN;
    HAL_GPIO_Init(SX_TB6612_PWM_GPIO_PORT, &gpio);
}

HAL_StatusTypeDef SX_STM32_InitOutputSafe(void)
{
    sx_tb6612_io_t io;

    if (htim3.Instance == NULL) return HAL_ERROR;

    io.context = NULL;
    io.set_standby = sx_motor_set_standby;
    io.set_inputs = sx_motor_set_inputs;
    io.set_pwm_permille = sx_motor_set_pwm;

    sx_motor_adapter_initialized = false;
    if (!sx_tb6612_init(&sx_motor, &io)) return HAL_ERROR;
    sx_motor_adapter_initialized = true;

    __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_3, 0u);
    if (HAL_TIM_PWM_Start(&htim3, TIM_CHANNEL_3) != HAL_OK) {
        (void)sx_tb6612_force_off(&sx_motor);
        sx_motor_adapter_initialized = false;
        return HAL_ERROR;
    }
    return HAL_OK;
}

void SX_STM32_GetOutputInterface(sx_output_interface_t *output)
{
    if (output == NULL) return;
    output->context = NULL;
    output->force_off = sx_output_hal_off;
    output->set_level_permille = sx_output_hal_set_level;
}

void SX_STM32_SetAppResultCallback(sx_stm32_app_result_callback_t callback,
                                   void *context)
{
    sx_app_result_callback = callback;
    sx_app_result_callback_context = context;
}

HAL_StatusTypeDef SX_STM32_StartUartRx(void)
{
    HAL_StatusTypeDef status;

    sx_byte_ring_init(&sx_uart_rx_ring);
    sx_uart_parser_init(&sx_uart_parser);
    sx_uart_tx_queue_init(&sx_uart_tx_queue);
    sx_uart_tx_active = false;
    sx_uart_tx_complete_pending = false;
    sx_uart_tx_error_pending = false;
    sx_uart_tx_completed_count = 0u;
    sx_uart_tx_failure_count = 0u;
    sx_uart_tx_initialized = true;
    sx_uart_adapter_initialized = true;

    status = HAL_UART_Receive_IT(&huart1, &sx_uart_rx_byte, 1u);
    if (status != HAL_OK) {
        sx_uart_adapter_initialized = false;
        sx_uart_tx_initialized = false;
    }
    return status;
}

void SX_STM32_UartRxCompleteCallback(UART_HandleTypeDef *huart)
{
    if ((huart == NULL) || (huart->Instance != USART1) || !sx_uart_adapter_initialized) return;
    if (!sx_byte_ring_push_isr(&sx_uart_rx_ring, sx_uart_rx_byte)) {
        /* Overflow is handled by foreground code; no crypto or actuator work in ISR. */
    }
    sx_last_rx_byte_ms = HAL_GetTick();
    (void)HAL_UART_Receive_IT(&huart1, &sx_uart_rx_byte, 1u);
}

void SX_STM32_UartErrorCallback(UART_HandleTypeDef *huart)
{
    if ((huart == NULL) || (huart->Instance != USART1) || !sx_uart_adapter_initialized) return;
    sx_uart_rx_ring.overflow = true;
    /* A UART error makes any in-flight TX frame uncertain; foreground drops it. */
    if (sx_uart_tx_active) {
        sx_uart_tx_error_pending = true;
    }
    (void)HAL_UART_AbortReceive_IT(&huart1);
    (void)HAL_UART_Receive_IT(&huart1, &sx_uart_rx_byte, 1u);
}

bool SX_STM32_UartTxReady(void)
{
    /* Reports local USART1 TX service initialisation, not remote peer presence. */
    return sx_uart_tx_initialized && sx_uart_adapter_initialized;
}

bool SX_STM32_UartTxCanAccept(void)
{
    return SX_STM32_UartTxReady() && !sx_uart_tx_queue_is_full(&sx_uart_tx_queue);
}

bool SX_STM32_UartTxEnqueueEnvelope(const uint8_t *envelope,
                                    size_t envelope_length)
{
    uint8_t wire_frame[SX_UART_MAX_FRAME_SIZE];
    size_t wire_length = 0u;

    if (!sx_uart_tx_initialized || (envelope == NULL)) {
        return false;
    }
    if ((envelope_length > SX_ENVELOPE_MAX_SIZE) ||
        !sx_uart_frame_encode(SX_UART_FRAME_AUTH_ENVELOPE,
                              envelope, (uint16_t)envelope_length,
                              wire_frame, sizeof(wire_frame), &wire_length)) {
        return false;
    }
    return sx_uart_tx_queue_push(&sx_uart_tx_queue, wire_frame, wire_length);
}

void SX_STM32_UartTxCompleteCallback(UART_HandleTypeDef *huart)
{
    if ((huart == NULL) || (huart->Instance != USART1) || !sx_uart_tx_active) return;
    sx_uart_tx_complete_pending = true;
}

void SX_STM32_UartTxProcess(void)
{
    const uint8_t *frame;
    uint16_t frame_length;

    if (!sx_uart_tx_initialized) {
        return;
    }

    if (sx_uart_tx_error_pending) {
        sx_uart_tx_error_pending = false;
        sx_uart_tx_complete_pending = false;
        if (sx_uart_tx_active) {
            (void)sx_uart_tx_queue_pop(&sx_uart_tx_queue);
            sx_uart_tx_active = false;
            sx_uart_tx_failure_count++;
        }
    } else if (sx_uart_tx_complete_pending) {
        sx_uart_tx_complete_pending = false;
        if (sx_uart_tx_active) {
            (void)sx_uart_tx_queue_pop(&sx_uart_tx_queue);
            sx_uart_tx_active = false;
            sx_uart_tx_completed_count++;
        }
    }

    if (sx_uart_tx_active ||
        !sx_uart_tx_queue_peek(&sx_uart_tx_queue, &frame, &frame_length)) {
        return;
    }

    {
        HAL_StatusTypeDef status = HAL_UART_Transmit_IT(
            &huart1, (uint8_t *)frame, frame_length);
        if (status == HAL_OK) {
            sx_uart_tx_active = true;
        } else if (status == HAL_ERROR) {
            (void)sx_uart_tx_queue_pop(&sx_uart_tx_queue);
            sx_uart_tx_failure_count++;
        }
        /* HAL_BUSY is transient: keep the head frame and retry next foreground pass. */
    }
}

bool SX_STM32_UartTxBusy(void)
{
    return sx_uart_tx_active || !sx_uart_tx_queue_is_empty(&sx_uart_tx_queue);
}

uint8_t SX_STM32_UartTxQueueCount(void)
{
    return sx_uart_tx_queue_count(&sx_uart_tx_queue);
}

uint32_t SX_STM32_UartTxCompletedCount(void)
{
    return sx_uart_tx_completed_count;
}

uint32_t SX_STM32_UartTxFailureCount(void)
{
    return sx_uart_tx_failure_count;
}

void SX_STM32_Process(sx_app_core_t *app, uint32_t now_ms)
{
    uint8_t byte;
    sx_uart_frame_t frame;

    if ((app == NULL) || !sx_uart_adapter_initialized) return;

    if (sx_byte_ring_take_overflow(&sx_uart_rx_ring)) {
        sx_uart_parser_reset(&sx_uart_parser);
        sx_app_force_off(app);
    }
    if (sx_uart_parser_is_active(&sx_uart_parser)) {
        /*
         * sx_last_rx_byte_ms is written by the RX ISR and may be NEWER than now_ms,
         * which was sampled earlier. An unsigned subtraction would then wrap to a
         * huge value and wrongly reset a frame that is still being received.
         */
        int32_t idle_ms = (int32_t)(now_ms - sx_last_rx_byte_ms);
        if (idle_ms > (int32_t)SX_UART_FRAME_TIMEOUT_MS) {
            sx_uart_parser_reset(&sx_uart_parser);
        }
    }

    while (sx_byte_ring_pop(&sx_uart_rx_ring, &byte)) {
        sx_uart_parse_result_t parsed = sx_uart_parser_feed(&sx_uart_parser, byte, &frame);
        if (parsed == SX_UART_PARSE_COMPLETE) {
            if (frame.frame_type == SX_UART_FRAME_LINK_STATUS) {
                sx_app_process_link_status(app, frame.payload, now_ms);
            } else if (frame.frame_type == SX_UART_FRAME_AUTH_ENVELOPE) {
                sx_app_result_t result = sx_app_process_envelope(
                    app, frame.payload, frame.payload_len, now_ms);
                if (sx_app_result_callback != NULL) {
                    sx_app_result_callback(sx_app_result_callback_context, &result);
                }
            }
        }
    }

    sx_app_tick(app, now_ms);
    SX_STM32_UartTxProcess();
}
