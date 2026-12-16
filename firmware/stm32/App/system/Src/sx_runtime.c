#include "sx_runtime.h"

#include <string.h>

#include "stm32f4xx_hal.h"
#include "sx_app_core.h"
#include "sx_board_config.h"
#include "sx_crypto_mbedtls.h"
#include "sx_event_queue.h"
#include "sx_message_id.h"
#include "sx_outbound.h"
#include "sx_platform_port_at24c256.h"
#include "sx_stm32_adapter.h"

/* Defined by the CubeMX-generated Core/Src/main.c. */
extern I2C_HandleTypeDef hi2c1;

#ifndef SX_RUNTIME_STATUS_INTERVAL_MS
#define SX_RUNTIME_STATUS_INTERVAL_MS 5000u
#endif
#ifndef SX_FIRMWARE_VERSION_MAJOR
#define SX_FIRMWARE_VERSION_MAJOR 0u
#endif
#ifndef SX_FIRMWARE_VERSION_MINOR
#define SX_FIRMWARE_VERSION_MINOR 0u
#endif
#ifndef SX_FIRMWARE_VERSION_PATCH
#define SX_FIRMWARE_VERSION_PATCH 0u
#endif

#define SX_RUNTIME_ACK_QUEUE_CAPACITY 8u
#define SX_RUNTIME_TX_MAX_RETRIES 3u
#ifndef SX_RUNTIME_TX_TIMEOUT_MS
#define SX_RUNTIME_TX_TIMEOUT_MS 500u
#endif

typedef struct {
    sx_outbound_ack_t items[SX_RUNTIME_ACK_QUEUE_CAPACITY];
    uint8_t head;
    uint8_t tail;
    uint8_t count;
    uint32_t dropped_count;
} sx_runtime_ack_queue_t;

typedef enum {
    SX_RUNTIME_TX_NONE = 0,
    SX_RUNTIME_TX_ACK,
    SX_RUNTIME_TX_EVENT,
    SX_RUNTIME_TX_STATUS
} sx_runtime_tx_kind_t;

static sx_app_core_t sx_runtime_app;
static sx_sequence_store_t sx_runtime_sequence_store;
static sx_sequence_store_t sx_runtime_outbound_sequence_store;
static sx_key_provider_t sx_runtime_key_provider;
static sx_crypto_provider_t sx_runtime_crypto_provider;
static sx_policy_store_t sx_runtime_policy_store;
static sx_output_interface_t sx_runtime_output;
static uint8_t sx_runtime_device_id[SX_SIZE_DEVICE_ID];
static sx_outbound_t sx_runtime_outbound;
static sx_message_id_generator_t sx_runtime_message_id_generator;
static sx_event_queue_t sx_runtime_event_queue;
static sx_runtime_ack_queue_t sx_runtime_ack_queue;

static bool sx_runtime_early_safe_done;
static bool sx_runtime_ready;
static bool sx_runtime_outbound_faulted;
static bool sx_runtime_pending_event_valid;
static sx_app_event_t sx_runtime_pending_event;
static sx_runtime_tx_kind_t sx_runtime_tx_kind;
static uint32_t sx_runtime_tx_completed_baseline;
static uint32_t sx_runtime_tx_failure_baseline;
static uint32_t sx_runtime_tx_started_ms;
static uint8_t sx_runtime_tx_retry_count;
static uint32_t sx_runtime_outbound_error_count;
static uint32_t sx_runtime_last_status_ms;
static bool sx_runtime_status_sent_once;
static sx_runtime_status_t sx_runtime_status = SX_RUNTIME_ERR_EARLY_SAFE_NOT_CALLED;

static void sx_runtime_event_sink(void *context, const sx_app_event_t *event)
{
    (void)context;
    /* Queue overflow is observable but never changes the security decision. */
    (void)sx_event_queue_push(&sx_runtime_event_queue, event);
}

static bool sx_runtime_ack_push(const sx_outbound_ack_t *ack)
{
    if ((ack == NULL) ||
        (sx_runtime_ack_queue.count >= SX_RUNTIME_ACK_QUEUE_CAPACITY)) {
        if (sx_runtime_ack_queue.dropped_count != UINT32_MAX) {
            sx_runtime_ack_queue.dropped_count++;
        }
        return false;
    }

    sx_runtime_ack_queue.items[sx_runtime_ack_queue.head] = *ack;
    sx_runtime_ack_queue.head = (uint8_t)(
        (sx_runtime_ack_queue.head + 1u) % SX_RUNTIME_ACK_QUEUE_CAPACITY);
    sx_runtime_ack_queue.count++;
    return true;
}

static const sx_outbound_ack_t *sx_runtime_ack_peek(void)
{
    if (sx_runtime_ack_queue.count == 0u) {
        return NULL;
    }
    return &sx_runtime_ack_queue.items[sx_runtime_ack_queue.tail];
}

static void sx_runtime_ack_pop(void)
{
    if (sx_runtime_ack_queue.count == 0u) {
        return;
    }
    (void)memset(&sx_runtime_ack_queue.items[sx_runtime_ack_queue.tail], 0,
                 sizeof(sx_runtime_ack_queue.items[0]));
    sx_runtime_ack_queue.tail = (uint8_t)(
        (sx_runtime_ack_queue.tail + 1u) % SX_RUNTIME_ACK_QUEUE_CAPACITY);
    sx_runtime_ack_queue.count--;
}

static void sx_runtime_on_app_result(void *context, const sx_app_result_t *result)
{
    sx_outbound_ack_t ack;
    (void)context;

    if (sx_outbound_ack_from_app_result(result, &ack)) {
        (void)sx_runtime_ack_push(&ack);
    }
}

static void sx_runtime_tx_wait_begin(sx_runtime_tx_kind_t kind, uint32_t now_ms)
{
    sx_runtime_tx_kind = kind;
    sx_runtime_tx_completed_baseline = SX_STM32_UartTxCompletedCount();
    sx_runtime_tx_failure_baseline = SX_STM32_UartTxFailureCount();
    sx_runtime_tx_started_ms = now_ms;
}

static void sx_runtime_tx_wait_service(uint32_t now_ms)
{
    uint32_t completed;
    uint32_t failed;

    if (sx_runtime_tx_kind == SX_RUNTIME_TX_NONE) {
        return;
    }

    completed = SX_STM32_UartTxCompletedCount();
    failed = SX_STM32_UartTxFailureCount();

    if (completed != sx_runtime_tx_completed_baseline) {
        if (sx_runtime_tx_kind == SX_RUNTIME_TX_ACK) {
            sx_runtime_ack_pop();
        } else if (sx_runtime_tx_kind == SX_RUNTIME_TX_EVENT) {
            sx_runtime_pending_event_valid = false;
            (void)memset(&sx_runtime_pending_event, 0,
                         sizeof(sx_runtime_pending_event));
        } else if (sx_runtime_tx_kind == SX_RUNTIME_TX_STATUS) {
            sx_runtime_last_status_ms = now_ms;
            sx_runtime_status_sent_once = true;
        }
        sx_runtime_tx_kind = SX_RUNTIME_TX_NONE;
        sx_runtime_tx_retry_count = 0u;
        return;
    }

    if (failed != sx_runtime_tx_failure_baseline) {
        sx_runtime_tx_kind = SX_RUNTIME_TX_NONE;
        sx_runtime_tx_retry_count++;
        if (sx_runtime_tx_retry_count >= SX_RUNTIME_TX_MAX_RETRIES) {
            /* Preserve the pending ACK/event for diagnostics; stop burning sequence slots. */
            sx_runtime_outbound_faulted = true;
            sx_runtime_outbound_error_count++;
            sx_app_force_off(&sx_runtime_app);
        }
        return;
    }

    /* A missing HAL completion interrupt must not leave Runtime silently stuck. */
    if ((uint32_t)(now_ms - sx_runtime_tx_started_ms) > SX_RUNTIME_TX_TIMEOUT_MS) {
        sx_runtime_outbound_faulted = true;
        sx_runtime_outbound_error_count++;
        sx_runtime_tx_kind = SX_RUNTIME_TX_NONE;
        sx_app_force_off(&sx_runtime_app);
    }
}

static bool sx_runtime_build_and_enqueue_ack(void)
{
    const sx_outbound_ack_t *ack = sx_runtime_ack_peek();
    uint8_t envelope[SX_ENVELOPE_MAX_SIZE];
    size_t envelope_length = 0u;
    sx_outbound_error_t error;

    if (ack == NULL) {
        return false;
    }
    if (!sx_outbound_build_ack(&sx_runtime_outbound, ack,
                               envelope, sizeof(envelope), &envelope_length,
                               &error)) {
        sx_runtime_outbound_faulted = true;
        sx_runtime_outbound_error_count++;
        sx_app_force_off(&sx_runtime_app);
        return false;
    }
    if (!SX_STM32_UartTxEnqueueEnvelope(envelope, envelope_length)) {
        /* Queue capacity was checked in foreground immediately before this call. */
        sx_runtime_outbound_faulted = true;
        sx_runtime_outbound_error_count++;
        sx_app_force_off(&sx_runtime_app);
        return false;
    }
    sx_runtime_tx_wait_begin(SX_RUNTIME_TX_ACK, HAL_GetTick());
    return true;
}

static bool sx_runtime_capture_event(void)
{
    sx_app_event_t discarded;

    if (sx_runtime_pending_event_valid) {
        return true;
    }
    if (!sx_event_queue_peek(&sx_runtime_event_queue, &sx_runtime_pending_event)) {
        return false;
    }
    /* Keep an in-flight copy so queue priority eviction cannot remove it. */
    if (!sx_event_queue_pop(&sx_runtime_event_queue, &discarded)) {
        (void)memset(&sx_runtime_pending_event, 0,
                     sizeof(sx_runtime_pending_event));
        return false;
    }
    sx_runtime_pending_event_valid = true;
    return true;
}

static bool sx_runtime_build_and_enqueue_event(void)
{
    sx_outbound_event_t event;
    uint8_t envelope[SX_ENVELOPE_MAX_SIZE];
    size_t envelope_length = 0u;
    sx_outbound_error_t error;

    if (!sx_runtime_pending_event_valid) {
        return false;
    }
    if (!sx_outbound_event_from_app_event(&sx_runtime_pending_event, &event)) {
        sx_runtime_outbound_faulted = true;
        sx_runtime_outbound_error_count++;
        sx_app_force_off(&sx_runtime_app);
        return false;
    }
    if (!sx_outbound_build_event(&sx_runtime_outbound, &event,
                                 envelope, sizeof(envelope), &envelope_length,
                                 &error)) {
        sx_runtime_outbound_faulted = true;
        sx_runtime_outbound_error_count++;
        sx_app_force_off(&sx_runtime_app);
        return false;
    }
    if (!SX_STM32_UartTxEnqueueEnvelope(envelope, envelope_length)) {
        sx_runtime_outbound_faulted = true;
        sx_runtime_outbound_error_count++;
        sx_app_force_off(&sx_runtime_app);
        return false;
    }
    sx_runtime_tx_wait_begin(SX_RUNTIME_TX_EVENT, HAL_GetTick());
    return true;
}

static bool sx_runtime_build_and_enqueue_status(uint32_t now_ms)
{
    sx_outbound_status_t status;
    uint8_t envelope[SX_ENVELOPE_MAX_SIZE];
    size_t envelope_length = 0u;
    sx_outbound_error_t error;

    if (!sx_outbound_status_from_app_core(
            &sx_runtime_app,
            SX_FIRMWARE_VERSION_MAJOR,
            SX_FIRMWARE_VERSION_MINOR,
            SX_FIRMWARE_VERSION_PATCH,
            now_ms / 1000u,
            SX_STM32_UartTxReady(),
            (SX_Runtime_EventCount() > 0u) || sx_runtime_pending_event_valid,
            &status)) {
        sx_runtime_outbound_faulted = true;
        sx_runtime_outbound_error_count++;
        sx_app_force_off(&sx_runtime_app);
        return false;
    }

    /* EDGE_WIFI_UP reflects a fresh ESP32 link-status heartbeat, not stale state. */
    if (!sx_runtime_app.link_seen || !sx_runtime_app.link_online ||
        ((uint32_t)(now_ms - sx_runtime_app.last_link_status_ms) > SX_LINK_TIMEOUT_MS)) {
        status.flags = (uint8_t)(status.flags & (uint8_t)(~SX_STATUS_FLAG_EDGE_WIFI_UP));
    }

    if (!sx_outbound_build_status(&sx_runtime_outbound, &status,
                                  envelope, sizeof(envelope), &envelope_length,
                                  &error)) {
        sx_runtime_outbound_faulted = true;
        sx_runtime_outbound_error_count++;
        sx_app_force_off(&sx_runtime_app);
        return false;
    }
    if (!SX_STM32_UartTxEnqueueEnvelope(envelope, envelope_length)) {
        sx_runtime_outbound_faulted = true;
        sx_runtime_outbound_error_count++;
        sx_app_force_off(&sx_runtime_app);
        return false;
    }
    sx_runtime_tx_wait_begin(SX_RUNTIME_TX_STATUS, now_ms);
    return true;
}

static void sx_runtime_outbound_process(uint32_t now_ms)
{
    if (sx_runtime_outbound_faulted) {
        return;
    }

    sx_runtime_tx_wait_service(now_ms);
    if (sx_runtime_outbound_faulted ||
        (sx_runtime_tx_kind != SX_RUNTIME_TX_NONE) ||
        SX_STM32_UartTxBusy() || !SX_STM32_UartTxCanAccept()) {
        return;
    }

    /* ACKs are prioritised over queued security events and periodic STATUS. */
    if (sx_runtime_ack_queue.count > 0u) {
        (void)sx_runtime_build_and_enqueue_ack();
        return;
    }

    if (!sx_runtime_pending_event_valid &&
        (SX_Runtime_EventCount() > 0u)) {
        (void)sx_runtime_capture_event();
    }
    if (sx_runtime_pending_event_valid) {
        (void)sx_runtime_build_and_enqueue_event();
        return;
    }

    if ((!sx_runtime_status_sent_once) ||
        ((uint32_t)(now_ms - sx_runtime_last_status_ms) >=
         SX_RUNTIME_STATUS_INTERVAL_MS)) {
        (void)sx_runtime_build_and_enqueue_status(now_ms);
    }
}

void SX_Runtime_EarlySafeInit(void)
{
    sx_event_queue_init(&sx_runtime_event_queue);
    (void)memset(&sx_runtime_ack_queue, 0, sizeof(sx_runtime_ack_queue));
    (void)memset(&sx_runtime_pending_event, 0, sizeof(sx_runtime_pending_event));
    sx_runtime_pending_event_valid = false;
    sx_runtime_tx_kind = SX_RUNTIME_TX_NONE;
    sx_runtime_outbound_faulted = false;
    sx_runtime_outbound_error_count = 0u;
    sx_runtime_tx_retry_count = 0u;
    sx_runtime_tx_started_ms = 0u;
    sx_runtime_status_sent_once = false;
    sx_runtime_last_status_ms = 0u;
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

    /* TIM3 must already be configured by CubeMX. Keep the output baseline unchanged. */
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

    SX_Platform_AT24C256_BindOutboundSequenceStore(
        &sx_runtime_outbound_sequence_store);
    if (!sx_message_id_generator_init(
            &sx_runtime_message_id_generator,
            &sx_runtime_outbound,
            sx_runtime_device_id,
            1u,
            &sx_runtime_key_provider,
            sx_crypto_mbedtls_sign_callback,
            NULL) ||
        !sx_outbound_init(
            &sx_runtime_outbound,
            sx_runtime_device_id,
            1u,
            &sx_runtime_outbound_sequence_store,
            &sx_runtime_key_provider,
            sx_crypto_mbedtls_sign_callback,
            NULL,
            sx_message_id_generate,
            &sx_runtime_message_id_generator)) {
        SX_STM32_ForceOutputOffEarly();
        sx_runtime_status = SX_RUNTIME_ERR_OUTBOUND_INIT;
        return sx_runtime_status;
    }

    SX_STM32_SetAppResultCallback(sx_runtime_on_app_result, NULL);

    /* USART1 RX remains interrupt-driven; TX uses the same UART with HAL IT. */
    if (SX_STM32_StartUartRx() != HAL_OK) {
        sx_app_force_off(&sx_runtime_app);
        SX_STM32_ForceOutputOffEarly();
        sx_runtime_status = SX_RUNTIME_ERR_UART_RX_START;
        return sx_runtime_status;
    }

    sx_runtime_ready = true;
    sx_runtime_status = SX_RUNTIME_OK;
    return SX_RUNTIME_OK;
}

void SX_Runtime_Process(void)
{
    uint32_t now_ms;

    if (!sx_runtime_ready) {
        return;
    }

    now_ms = HAL_GetTick();
    SX_STM32_Process(&sx_runtime_app, now_ms);
    sx_runtime_outbound_process(now_ms);
    SX_STM32_UartTxProcess();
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

uint8_t SX_Runtime_PendingAckCount(void)
{
    return sx_runtime_ack_queue.count;
}

uint32_t SX_Runtime_DroppedAckCount(void)
{
    return sx_runtime_ack_queue.dropped_count;
}

uint32_t SX_Runtime_OutboundErrorCount(void)
{
    return sx_runtime_outbound_error_count;
}

bool SX_Runtime_OutboundFaulted(void)
{
    return sx_runtime_outbound_faulted;
}
