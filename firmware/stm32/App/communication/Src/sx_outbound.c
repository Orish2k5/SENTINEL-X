#include "sx_outbound.h"

#include <string.h>

static void sx_write_u16_be(uint8_t *p, uint16_t value)
{
    p[0] = (uint8_t)(value >> 8);
    p[1] = (uint8_t)value;
}

static void sx_write_u32_be(uint8_t *p, uint32_t value)
{
    p[0] = (uint8_t)(value >> 24);
    p[1] = (uint8_t)(value >> 16);
    p[2] = (uint8_t)(value >> 8);
    p[3] = (uint8_t)value;
}

static void sx_write_u64_be(uint8_t *p, uint64_t value)
{
    uint8_t i;
    for (i = 0u; i < 8u; ++i) {
        p[i] = (uint8_t)(value >> (56u - (8u * i)));
    }
}

static void sx_secure_zero(void *memory, size_t length)
{
    volatile uint8_t *p = (volatile uint8_t *)memory;
    while (length > 0u) {
        *p++ = 0u;
        --length;
    }
}

static void sx_set_error(sx_outbound_error_t *error, sx_outbound_error_t value)
{
    if (error != NULL) {
        *error = value;
    }
}

static bool sx_valid_output_state(uint8_t state, uint16_t level)
{
    if ((state != 0u) && (state != 1u) && (state != 255u)) {
        return false;
    }
    if (state == 255u) {
        return level == 65535u;
    }
    return level <= 1000u;
}

static bool sx_valid_uuid(const uint8_t id[SX_SIZE_MESSAGE_ID])
{
    uint8_t version;
    if (id == NULL) {
        return false;
    }
    version = (uint8_t)(id[6] >> 4);
    return (version >= 1u) && (version <= 8u) && ((id[8] & 0xC0u) == 0x80u);
}

bool sx_outbound_init(
    sx_outbound_t *outbound,
    const uint8_t device_id[SX_SIZE_DEVICE_ID],
    uint8_t key_id,
    const sx_sequence_store_t *outbound_sequence_store,
    const sx_key_provider_t *key_provider,
    sx_outbound_hmac_sign_fn sign,
    void *sign_context,
    sx_outbound_message_id_fn generate_message_id,
    void *message_id_context)
{
    uint64_t high_water_mark = 0u;

    if ((outbound == NULL) || (device_id == NULL) || (key_id != 1u) ||
        (outbound_sequence_store == NULL) ||
        (outbound_sequence_store->load == NULL) ||
        (outbound_sequence_store->commit == NULL) ||
        (key_provider == NULL) || (key_provider->get_key == NULL) ||
        (sign == NULL) || (generate_message_id == NULL)) {
        return false;
    }

    (void)memset(outbound, 0, sizeof(*outbound));
    outbound->ready = false;
    if (!outbound_sequence_store->load(outbound_sequence_store->context,
                                       &high_water_mark)) {
        return false;
    }

    (void)memcpy(outbound->device_id, device_id, SX_SIZE_DEVICE_ID);
    outbound->key_id = key_id;
    outbound->sequence_store = *outbound_sequence_store;
    outbound->key_provider = *key_provider;
    outbound->sign = sign;
    outbound->sign_context = sign_context;
    outbound->generate_message_id = generate_message_id;
    outbound->message_id_context = message_id_context;
    outbound->high_water_mark = high_water_mark;
    outbound->ready = true;
    return true;
}

static bool sx_outbound_build_envelope(
    sx_outbound_t *outbound,
    uint8_t message_type,
    uint16_t operation_code,
    const uint8_t *payload,
    uint16_t payload_length,
    uint8_t *envelope_out,
    size_t envelope_capacity,
    size_t *envelope_length,
    sx_outbound_error_t *error)
{
    uint8_t staged[SX_ENVELOPE_MAX_SIZE];
    uint8_t key[SX_DEVICE_KEY_SIZE];
    uint8_t message_id[SX_SIZE_MESSAGE_ID];
    uint64_t sequence;
    size_t authenticated_length;
    size_t total_length;
    bool key_loaded = false;

    if (envelope_length != NULL) {
        *envelope_length = 0u;
    }
    if ((outbound == NULL) || (payload == NULL) || (envelope_out == NULL) ||
        (envelope_length == NULL)) {
        sx_set_error(error, SX_OUTBOUND_ERR_ARGUMENT);
        return false;
    }
    if (!outbound->ready) {
        sx_set_error(error, SX_OUTBOUND_ERR_NOT_READY);
        return false;
    }
    if (payload_length > SX_ENVELOPE_MAX_PAYLOAD) {
        sx_set_error(error, SX_OUTBOUND_ERR_INVALID_FIELDS);
        return false;
    }
    total_length = (size_t)SX_ENVELOPE_HEADER_SIZE + payload_length + SX_ENVELOPE_TAG_SIZE;
    if (envelope_capacity < total_length) {
        sx_set_error(error, SX_OUTBOUND_ERR_BUFFER_TOO_SMALL);
        return false;
    }
    if (outbound->high_water_mark == UINT64_MAX) {
        sx_set_error(error, SX_OUTBOUND_ERR_SEQUENCE_EXHAUSTED);
        return false;
    }
    sequence = outbound->high_water_mark + 1u;

    (void)memset(staged, 0, sizeof(staged));
    (void)memset(key, 0, sizeof(key));
    (void)memset(message_id, 0, sizeof(message_id));

    if (!outbound->generate_message_id(outbound->message_id_context, message_id) ||
        !sx_valid_uuid(message_id)) {
        sx_secure_zero(staged, sizeof(staged));
        sx_secure_zero(key, sizeof(key));
        sx_secure_zero(message_id, sizeof(message_id));
        sx_set_error(error, SX_OUTBOUND_ERR_MESSAGE_ID);
        return false;
    }

    staged[SX_OFF_MAGIC] = SX_ENVELOPE_MAGIC_0;
    staged[SX_OFF_MAGIC + 1u] = SX_ENVELOPE_MAGIC_1;
    staged[SX_OFF_PROTOCOL_VERSION] = SX_PROTOCOL_VERSION;
    staged[SX_OFF_MESSAGE_TYPE] = message_type;
    (void)memcpy(&staged[SX_OFF_DEVICE_ID], outbound->device_id, SX_SIZE_DEVICE_ID);
    staged[SX_OFF_KEY_ID] = outbound->key_id;
    sx_write_u64_be(&staged[SX_OFF_SEQUENCE], sequence);
    (void)memcpy(&staged[SX_OFF_MESSAGE_ID], message_id, SX_SIZE_MESSAGE_ID);
    sx_write_u16_be(&staged[SX_OFF_OPERATION_CODE], operation_code);
    sx_write_u16_be(&staged[SX_OFF_PAYLOAD_LEN], payload_length);
    (void)memcpy(&staged[SX_OFF_PAYLOAD], payload, payload_length);
    authenticated_length = (size_t)SX_ENVELOPE_HEADER_SIZE + payload_length;

    key_loaded = outbound->key_provider.get_key(outbound->key_provider.context,
                                                 outbound->key_id, key);
    if (!key_loaded) {
        sx_secure_zero(staged, sizeof(staged));
        sx_secure_zero(key, sizeof(key));
        sx_secure_zero(message_id, sizeof(message_id));
        sx_set_error(error, SX_OUTBOUND_ERR_KEY_UNAVAILABLE);
        return false;
    }

    if (outbound->sign(outbound->sign_context, key, staged, authenticated_length,
                       &staged[authenticated_length]) != 1) {
        sx_secure_zero(staged, sizeof(staged));
        sx_secure_zero(key, sizeof(key));
        sx_secure_zero(message_id, sizeof(message_id));
        sx_set_error(error, SX_OUTBOUND_ERR_SIGN);
        return false;
    }
    sx_secure_zero(key, sizeof(key));
    sx_secure_zero(message_id, sizeof(message_id));

    /* Commit before exposing the envelope to the transport. Gaps are permitted. */
    if (!outbound->sequence_store.commit(outbound->sequence_store.context, sequence)) {
        sx_secure_zero(staged, sizeof(staged));
        sx_set_error(error, SX_OUTBOUND_ERR_STORAGE);
        return false;
    }

    outbound->high_water_mark = sequence;
    (void)memcpy(envelope_out, staged, total_length);
    *envelope_length = total_length;
    sx_secure_zero(staged, sizeof(staged));
    sx_set_error(error, SX_OUTBOUND_OK);
    return true;
}

bool sx_outbound_build_ack(sx_outbound_t *outbound,
                           const sx_outbound_ack_t *ack,
                           uint8_t *envelope_out, size_t envelope_capacity,
                           size_t *envelope_length,
                           sx_outbound_error_t *error)
{
    uint8_t payload[SX_OUTBOUND_ACK_PAYLOAD_SIZE];

    if (ack == NULL) {
        if (envelope_length != NULL) *envelope_length = 0u;
        sx_set_error(error, SX_OUTBOUND_ERR_ARGUMENT);
        return false;
    }
    if ((ack->execution_state > 2u) ||
        !sx_valid_uuid(ack->correlation_message_id) ||
        !sx_valid_output_state(ack->output_state, ack->output_level_permille)) {
        if (envelope_length != NULL) *envelope_length = 0u;
        sx_set_error(error, SX_OUTBOUND_ERR_INVALID_FIELDS);
        return false;
    }

    (void)memcpy(&payload[0], ack->correlation_message_id, SX_SIZE_MESSAGE_ID);
    sx_write_u64_be(&payload[16], ack->correlation_sequence);
    sx_write_u16_be(&payload[24], ack->result_code);
    payload[26] = ack->execution_state;
    sx_write_u32_be(&payload[27], ack->active_policy_version);
    payload[31] = ack->output_state;
    sx_write_u16_be(&payload[32], ack->output_level_permille);

    return sx_outbound_build_envelope(outbound, SX_MSG_ACK, ack->operation_code,
                                      payload, sizeof(payload), envelope_out,
                                      envelope_capacity, envelope_length, error);
}

static bool sx_valid_event_code(uint16_t event_code)
{
    return (event_code >= SX_EVENT_AUTH_FAILURE) &&
           (event_code <= SX_EVENT_SAFE_MODE_ENTERED);
}

static bool sx_uuid_is_zero(const uint8_t id[SX_SIZE_MESSAGE_ID])
{
    uint8_t difference = 0u;
    size_t i;
    for (i = 0u; i < SX_SIZE_MESSAGE_ID; ++i) {
        difference |= id[i];
    }
    return difference == 0u;
}

bool sx_outbound_build_event(sx_outbound_t *outbound,
                             const sx_outbound_event_t *event,
                             uint8_t *envelope_out, size_t envelope_capacity,
                             size_t *envelope_length,
                             sx_outbound_error_t *error)
{
    uint8_t payload[SX_OUTBOUND_EVENT_PAYLOAD_SIZE];

    if (event == NULL) {
        if (envelope_length != NULL) *envelope_length = 0u;
        sx_set_error(error, SX_OUTBOUND_ERR_ARGUMENT);
        return false;
    }
    if (!sx_valid_event_code(event->event_code) || (event->severity > 3u) ||
        (!sx_uuid_is_zero(event->related_message_id) &&
         !sx_valid_uuid(event->related_message_id)) ||
        !sx_valid_output_state(event->output_state, event->output_level_permille)) {
        if (envelope_length != NULL) *envelope_length = 0u;
        sx_set_error(error, SX_OUTBOUND_ERR_INVALID_FIELDS);
        return false;
    }

    payload[0] = event->severity;
    (void)memcpy(&payload[1], event->related_message_id, SX_SIZE_MESSAGE_ID);
    sx_write_u32_be(&payload[17], event->active_policy_version);
    payload[21] = event->output_state;
    sx_write_u16_be(&payload[22], event->output_level_permille);

    return sx_outbound_build_envelope(outbound, SX_MSG_EVENT, event->event_code,
                                      payload, sizeof(payload), envelope_out,
                                      envelope_capacity, envelope_length, error);
}

bool sx_outbound_build_status(sx_outbound_t *outbound,
                              const sx_outbound_status_t *status,
                              uint8_t *envelope_out, size_t envelope_capacity,
                              size_t *envelope_length,
                              sx_outbound_error_t *error)
{
    uint8_t payload[SX_OUTBOUND_STATUS_PAYLOAD_SIZE];

    if (status == NULL) {
        if (envelope_length != NULL) *envelope_length = 0u;
        sx_set_error(error, SX_OUTBOUND_ERR_ARGUMENT);
        return false;
    }
    if (((status->flags & (uint8_t)(~SX_STATUS_FLAG_MASK)) != 0u) ||
        !sx_valid_output_state(status->output_state, status->output_level_permille)) {
        if (envelope_length != NULL) *envelope_length = 0u;
        sx_set_error(error, SX_OUTBOUND_ERR_INVALID_FIELDS);
        return false;
    }

    payload[0] = status->fw_major;
    payload[1] = status->fw_minor;
    payload[2] = status->fw_patch;
    payload[3] = status->flags;
    sx_write_u32_be(&payload[4], status->active_policy_version);
    sx_write_u64_be(&payload[8], status->last_rx_sequence);
    sx_write_u32_be(&payload[16], status->uptime_seconds);
    payload[20] = status->output_state;
    sx_write_u16_be(&payload[21], status->output_level_permille);
    sx_write_u32_be(&payload[23], status->accepted_count);
    sx_write_u32_be(&payload[27], status->rejected_count);

    return sx_outbound_build_envelope(outbound, SX_MSG_STATUS, 0u,
                                      payload, sizeof(payload), envelope_out,
                                      envelope_capacity, envelope_length, error);
}

uint64_t sx_outbound_high_water(const sx_outbound_t *outbound)
{
    return outbound != NULL ? outbound->high_water_mark : 0u;
}

bool sx_outbound_ack_from_app_result(const sx_app_result_t *result,
                                     sx_outbound_ack_t *ack)
{
    if ((result == NULL) || (ack == NULL) || !result->ack_required ||
        (result->execution_state > 2u) ||
        !sx_valid_uuid(result->correlation_message_id) ||
        !sx_valid_output_state(result->output_state, result->output_level_permille)) {
        return false;
    }

    (void)memset(ack, 0, sizeof(*ack));
    (void)memcpy(ack->correlation_message_id, result->correlation_message_id,
                 SX_SIZE_MESSAGE_ID);
    ack->correlation_sequence = result->correlation_sequence;
    ack->operation_code = result->operation_code;
    ack->result_code = (uint16_t)result->result_code;
    ack->execution_state = result->execution_state;
    ack->active_policy_version = result->active_policy_version;
    ack->output_state = result->output_state;
    ack->output_level_permille = result->output_level_permille;
    return true;
}

bool sx_outbound_event_from_app_event(const sx_app_event_t *app_event,
                                      sx_outbound_event_t *event)
{
    if ((app_event == NULL) || (event == NULL) ||
        !sx_valid_event_code(app_event->event_code) || (app_event->severity > 3u) ||
        ((!sx_uuid_is_zero(app_event->related_message_id)) &&
         !sx_valid_uuid(app_event->related_message_id)) ||
        !sx_valid_output_state(app_event->output_state, app_event->output_level_permille)) {
        return false;
    }

    (void)memset(event, 0, sizeof(*event));
    event->event_code = app_event->event_code;
    event->severity = app_event->severity;
    (void)memcpy(event->related_message_id, app_event->related_message_id,
                 SX_SIZE_MESSAGE_ID);
    event->active_policy_version = app_event->active_policy_version;
    event->output_state = app_event->output_state;
    event->output_level_permille = app_event->output_level_permille;
    return true;
}

bool sx_outbound_status_from_app_core(const sx_app_core_t *app,
                                      uint8_t fw_major, uint8_t fw_minor,
                                      uint8_t fw_patch, uint32_t uptime_seconds,
                                      bool uart_link_up, bool event_queue_nonempty,
                                      sx_outbound_status_t *status)
{
    bool safe_mode;
    if ((app == NULL) || (status == NULL) ||
        !sx_valid_output_state(app->output_state, app->output_level_permille)) {
        return false;
    }

    safe_mode = !app->policy_valid || !app->storage_ready || !app->replay_guard.ready;
    (void)memset(status, 0, sizeof(*status));
    status->fw_major = fw_major;
    status->fw_minor = fw_minor;
    status->fw_patch = fw_patch;
    if (safe_mode) status->flags |= SX_STATUS_FLAG_SAFE_MODE;
    if (uart_link_up) status->flags |= SX_STATUS_FLAG_UART_LINK_UP;
    if (app->link_seen && app->link_online) status->flags |= SX_STATUS_FLAG_EDGE_WIFI_UP;
    if (event_queue_nonempty) status->flags |= SX_STATUS_FLAG_EVENT_QUEUE_NONEMPTY;
    status->active_policy_version = app->policy_valid ? app->active_policy.version : 0u;
    status->last_rx_sequence = sx_replay_guard_high_water(&app->replay_guard);
    status->uptime_seconds = uptime_seconds;
    status->output_state = app->output_state;
    status->output_level_permille = app->output_level_permille;
    status->accepted_count = app->accepted_count;
    status->rejected_count = app->rejected_count;
    return true;
}
