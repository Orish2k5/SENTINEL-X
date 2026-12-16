#include "sx_runtime.h"

#include "stm32f4xx_hal.h"
#include "sx_app_core.h"
#include "sx_board_config.h"
#include "sx_event_queue.h"
#include "sx_platform_port_at24c256.h"
#include "sx_stm32_adapter.h"

/* Defined by the CubeMX-generated Core/Src/main.c. */
extern I2C_HandleTypeDef hi2c1;

static sx_app_core_t sx_runtime_app;
static sx_sequence_store_t sx_runtime_sequence_store;
static sx_key_provider_t sx_runtime_key_provider;
static sx_crypto_provider_t sx_runtime_crypto_provider;
static sx_policy_store_t sx_runtime_policy_store;
static sx_output_interface_t sx_runtime_output;
static uint8_t sx_runtime_device_id[SX_SIZE_DEVICE_ID];

static bool sx_runtime_early_safe_done;
static bool sx_runtime_ready;
static sx_runtime_status_t sx_runtime_status = SX_RUNTIME_ERR_EARLY_SAFE_NOT_CALLED;

static sx_event_queue_t sx_runtime_event_queue;

static void sx_runtime_event_sink(void *context, const sx_app_event_t *event)
{
    (void)context;
    /* Queue overflow is observable but never changes the security decision. */
    (void)sx_event_queue_push(&sx_runtime_event_queue, event);
}

void SX_Runtime_EarlySafeInit(void)
{
    sx_event_queue_init(&sx_runtime_event_queue);
    sx_runtime_ready = false;
    sx_runtime_early_safe_done = true;
    sx_runtime_status = SX_RUNTIME_ERR_EARLY_SAFE_NOT_CALLED;
    SX_STM32_ForceOutputOffEarly();
}

sx_runtime_status_t SX_Runtime_Init(void)
{
    sx_runtime_ready = false;

    if (!sx_runtime_early_safe_done) {
        sx_runtime_status = SX_RUNTIME_ERR_EARLY_SAFE_NOT_CALLED;
        SX_STM32_ForceOutputOffEarly();
        return sx_runtime_status;
    }

    /* TIM3 must already be configured by CubeMX. Motor stays in STBY during init. */
    if (SX_STM32_InitOutputSafe() != HAL_OK) {
        SX_STM32_ForceOutputOffEarly();
        sx_runtime_status = SX_RUNTIME_ERR_OUTPUT_INIT;
        return sx_runtime_status;
    }

    /* I2C1 must already be configured by CubeMX. Never auto-provision erased EEPROM. */
    if (!SX_Platform_AT24C256_Init(&hi2c1, SX_AT24C256_I2C_ADDRESS_7BIT)) {
        SX_STM32_ForceOutputOffEarly();
        sx_runtime_status = SX_RUNTIME_ERR_EEPROM_PROBE;
        return sx_runtime_status;
    }

    SX_Platform_AT24C256_BindInterfaces(&sx_runtime_sequence_store,
                                        &sx_runtime_key_provider,
                                        &sx_runtime_crypto_provider,
                                        &sx_runtime_policy_store);

    sx_device_id_make(sx_runtime_device_id, "SX-001");
    SX_STM32_GetOutputInterface(&sx_runtime_output);

    /*
     * Rate limiting now uses an in-memory token bucket. Commands
     * still cannot be authorized without a provisioned device key and valid policy.
     */
    if (!sx_app_core_init(&sx_runtime_app,
                          sx_runtime_device_id,
                          &sx_runtime_sequence_store,
                          &sx_runtime_key_provider,
                          &sx_runtime_crypto_provider,
                          &sx_runtime_policy_store,
                          SX_Platform_AT24C256_RateLimitAllow,
                          NULL,
                          &sx_runtime_output)) {
        SX_STM32_ForceOutputOffEarly();
        sx_runtime_status = SX_RUNTIME_ERR_SEQUENCE_STORE_UNPROVISIONED_OR_INVALID;
        return sx_runtime_status;
    }
    sx_app_core_set_event_sink(&sx_runtime_app, sx_runtime_event_sink, NULL);

    /* USART1 must already be configured and its global interrupt enabled. */
    if (SX_STM32_StartUartRx() != HAL_OK) {
        sx_app_force_off(&sx_runtime_app);
        SX_STM32_ForceOutputOffEarly();
        sx_runtime_status = SX_RUNTIME_ERR_UART_RX_START;
        return sx_runtime_status;
    }

    sx_runtime_ready = true;
    sx_runtime_status = SX_RUNTIME_OK;
    return sx_runtime_status;
}

void SX_Runtime_Process(void)
{
    if (!sx_runtime_ready) {
        return;
    }
    SX_STM32_Process(&sx_runtime_app, HAL_GetTick());
}

void SX_Runtime_ForceSafe(void)
{
    if (sx_runtime_ready) {
        sx_app_force_off(&sx_runtime_app);
    } else {
        SX_STM32_ForceOutputOffEarly();
    }
}

bool SX_Runtime_IsReady(void)
{
    return sx_runtime_ready;
}

sx_runtime_status_t SX_Runtime_GetStatus(void)
{
    return sx_runtime_status;
}

bool SX_Runtime_EventPeek(sx_app_event_t *event_out)
{
    return sx_event_queue_peek(&sx_runtime_event_queue, event_out);
}

bool SX_Runtime_EventPop(sx_app_event_t *event_out)
{
    return sx_event_queue_pop(&sx_runtime_event_queue, event_out);
}

uint8_t SX_Runtime_EventCount(void)
{
    return sx_event_queue_count(&sx_runtime_event_queue);
}

uint32_t SX_Runtime_DroppedEventCount(void)
{
    return sx_event_queue_dropped_count(&sx_runtime_event_queue);
}
