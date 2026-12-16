#include "sx_app_core.h"

#include <string.h>

static bool sx_policy_struct_valid(const sx_policy_v1_t *policy);

static void sx_app_emit_event(sx_app_core_t *app, uint16_t event_code,
                              uint8_t severity, bool correlate_request)
{
    sx_app_event_t event;

    if ((app == NULL) || (app->event_sink == NULL)) {
        return;
    }

    (void)memset(&event, 0, sizeof(event));
    event.event_code = event_code;
    event.severity = severity;
    if (correlate_request && app->current_request_authenticated) {
        (void)memcpy(event.related_message_id, app->current_message_id,
                     SX_SIZE_MESSAGE_ID);
    }
    event.active_policy_version = app->policy_valid
        ? app->active_policy.version : 0u;
    event.output_state = app->output_state;
    event.output_level_permille = app->output_level_permille;
    app->event_sink(app->event_sink_context, &event);
}

static void sx_app_emit_link_lost_once(sx_app_core_t *app)
{
    if ((app != NULL) && !app->link_lost_event_reported) {
        app->link_lost_event_reported = true;
        sx_app_emit_event(app, SX_APP_EVENT_LINK_LOST, 1u, false);
    }
}

static void sx_app_emit_result_event(sx_app_core_t *app,
                                     sx_app_result_code_t code)
{
    if (app == NULL) return;

    switch (code) {
    case SX_APP_RESULT_HMAC_INVALID:
    case SX_APP_RESULT_KEY_UNKNOWN:
        sx_app_emit_event(app, SX_APP_EVENT_AUTH_FAILURE, 2u, false);
        break;
    case SX_APP_RESULT_REPLAY:
        sx_app_emit_event(app, SX_APP_EVENT_REPLAY_REJECT, 2u, true);
        break;
    case SX_APP_RESULT_COMMAND_DENIED:
        sx_app_emit_event(app, SX_APP_EVENT_POLICY_DENY, 2u, true);
        break;
    case SX_APP_RESULT_RATE_LIMITED:
        sx_app_emit_event(app, SX_APP_EVENT_RATE_LIMIT, 1u, true);
        break;
    case SX_APP_RESULT_PARAMETER_INVALID:
    case SX_APP_RESULT_POLICY_VERSION_INVALID:
    case SX_APP_RESULT_PAYLOAD_INVALID:
    case SX_APP_RESULT_UNKNOWN_COMMAND:
        sx_app_emit_event(app, SX_APP_EVENT_PARAM_REJECT, 1u,
                          app->current_request_authenticated);
        break;
    case SX_APP_RESULT_STORAGE_UNAVAILABLE:
    case SX_APP_RESULT_PERSISTENCE_FAILED:
        sx_app_emit_event(app, SX_APP_EVENT_STORAGE_FAIL, 3u,
                          app->current_request_authenticated);
        break;
    case SX_APP_RESULT_SAFE_MODE:
        if (!app->safe_mode_event_reported) {
            app->safe_mode_event_reported = true;
            sx_app_emit_event(app, SX_APP_EVENT_SAFE_MODE_ENTERED, 3u, true);
        }
        break;
    case SX_APP_RESULT_LINK_OFFLINE:
        sx_app_emit_link_lost_once(app);
        break;
    case SX_APP_RESULT_SUCCESS:
        if (app->current_message_type == SX_MSG_POLICY_UPDATE) {
            app->safe_mode_event_reported = false;
            sx_app_emit_event(app, SX_APP_EVENT_POLICY_APPLIED, 0u, true);
        }
        break;
    default:
        break;
    }
}

static sx_app_result_t sx_result(sx_app_core_t *app, sx_app_result_code_t code,
                                 uint8_t execution_state)
{
    sx_app_result_t result;
    (void)memset(&result, 0, sizeof(result));
    result.result_code = code;
    result.execution_state = execution_state;
    result.output_state = app != NULL ? app->output_state : 255u;
    result.output_level_permille = app != NULL ? app->output_level_permille : 65535u;
    if (app != NULL) {
        result.ack_required = app->current_ack_required;
        result.active_policy_version = app->policy_valid
            ? app->active_policy.version : 0u;
        if (app->current_request_authenticated) {
            (void)memcpy(result.correlation_message_id, app->current_message_id,
                         SX_SIZE_MESSAGE_ID);
            result.correlation_sequence = app->current_sequence;
            result.operation_code = app->current_operation_code;
        }
    }
    if ((app != NULL) && (code == SX_APP_RESULT_SUCCESS)) {
        app->accepted_count++;
    } else if (app != NULL) {
        app->rejected_count++;
    }
    sx_app_emit_result_event(app, code);
    return result;
}

static bool sx_force_output_off(sx_app_core_t *app)
{
    bool ok = false;

    if (app == NULL) {
        return false;
    }
    if (app->output.force_off != NULL) {
        ok = app->output.force_off(app->output.context);
    } else if (app->output.set_level_permille != NULL) {
        ok = app->output.set_level_permille(app->output.context, 0u);
    }

    /* Unknown is safer than claiming OFF if the hardware adapter reports failure. */
    app->output_state = ok ? 0u : 255u;
    app->output_level_permille = ok ? 0u : 65535u;
    return ok;
}

void sx_app_force_off(sx_app_core_t *app)
{
    (void)sx_force_output_off(app);
}

void sx_app_core_set_event_sink(sx_app_core_t *app,
                                sx_app_event_sink_fn sink, void *context)
{
    if (app == NULL) return;
    app->event_sink = sink;
    app->event_sink_context = context;
}

bool sx_app_core_init(sx_app_core_t *app,
                      const uint8_t device_id[SX_SIZE_DEVICE_ID],
                      const sx_sequence_store_t *sequence_store,
                      const sx_key_provider_t *key_provider,
                      const sx_crypto_provider_t *crypto_provider,
                      const sx_policy_store_t *policy_store,
                      sx_rate_limit_allow_fn rate_limit_allow,
                      void *rate_limit_context,
                      const sx_output_interface_t *output)
{
    bool sequence_ok;

    if ((app == NULL) || (device_id == NULL) || (sequence_store == NULL) ||
        (key_provider == NULL) || (crypto_provider == NULL) || (output == NULL)) {
        return false;
    }

    (void)memset(app, 0, sizeof(*app));
    (void)memcpy(app->device_id, device_id, SX_SIZE_DEVICE_ID);
    app->key_provider = *key_provider;
    app->crypto_provider = *crypto_provider;
    app->sequence_store = *sequence_store;
    app->output = *output;
    app->rate_limit_allow = rate_limit_allow;
    app->rate_limit_context = rate_limit_context;
    app->last_nonzero_level_permille = 1000u;
    app->output_state = 0u;
    app->output_level_permille = 0u;

    sequence_ok = sx_replay_guard_init(&app->replay_guard, sequence_store);
    app->storage_ready = sequence_ok;
    if (!sequence_ok) {
        sx_force_output_off(app);
        return false;
    }

    if (policy_store != NULL) {
        app->policy_store = *policy_store;
        if ((policy_store->load != NULL) && policy_store->load(policy_store->context, &app->active_policy) &&
            sx_policy_struct_valid(&app->active_policy)) {
            /* The backend must validate its persistent record CRC/generation/commit marker. */
            app->policy_valid = true;
        }
    }

    if (!sx_force_output_off(app)) {
        return false;
    }
    return true;
}

static bool sx_policy_struct_valid(const sx_policy_v1_t *policy)
{
    uint8_t i;
    uint8_t j;

    if ((policy == NULL) || (policy->version == 0u) ||
        (policy->max_commands_per_second < 1u) ||
        (policy->max_commands_per_second > 20u) ||
        (policy->entry_count < 1u) || (policy->entry_count > 8u) ||
        ((policy->flags & 0xFEu) != 0u)) {
        return false;
    }

    for (i = 0u; i < policy->entry_count; ++i) {
        const sx_policy_entry_t *entry = &policy->entries[i];
        bool bounds_valid = false;

        if (entry->allowed > 1u) {
            return false;
        }
        if (entry->min_value > entry->max_value) {
            return false;
        }
        switch (entry->command_code) {
        case SX_OP_SET_OUTPUT:
            bounds_valid = entry->max_value <= 1u;
            break;
        case SX_OP_SET_LEVEL:
            bounds_valid = entry->max_value <= 1000u;
            break;
        case SX_OP_GET_STATUS:
            bounds_valid = (entry->min_value == 0u) && (entry->max_value == 0u);
            break;
        default:
            bounds_valid = false;
            break;
        }
        if (!bounds_valid) {
            return false;
        }
        for (j = 0u; j < i; ++j) {
            if (policy->entries[j].command_code == entry->command_code) {
                return false;
            }
        }
    }
    return true;
}

/*
 * Highest level the active policy lets SET_LEVEL reach. SET_OUTPUT(on) and a
 * policy update must never exceed it, otherwise SET_OUTPUT would bypass the
 * SET_LEVEL limit. Returns 1000 when the policy has no SET_LEVEL entry.
 */
static uint16_t sx_policy_level_cap(const sx_policy_v1_t *policy, uint16_t *floor_level)
{
    uint8_t i;

    *floor_level = 0u;
    if (policy == NULL) {
        return 0u;
    }
    for (i = 0u; i < policy->entry_count; ++i) {
        const sx_policy_entry_t *entry = &policy->entries[i];
        if (entry->command_code == SX_OP_SET_LEVEL) {
            if (entry->allowed == 1u) {
                *floor_level = entry->min_value;
            }
            return entry->max_value;
        }
    }
    return 1000u;
}

static bool sx_policy_allows_command(const sx_policy_v1_t *policy,
                                     const sx_command_t *command)
{
    uint8_t i;
    uint16_t value;

    if ((policy == NULL) || (command == NULL)) {
        return false;
    }

    value = command->value;
    for (i = 0u; i < policy->entry_count; ++i) {
        const sx_policy_entry_t *entry = &policy->entries[i];
        if (entry->command_code == command->operation_code) {
            return (entry->allowed == 1u) &&
                   (value >= entry->min_value) && (value <= entry->max_value);
        }
    }
    return false;
}

/* Called after a policy becomes active: never keep running above its level cap. */
static void sx_enforce_policy_on_output(sx_app_core_t *app)
{
    uint16_t floor_level;
    uint16_t cap;

    if ((app == NULL) || !app->policy_valid) {
        return;
    }
    cap = sx_policy_level_cap(&app->active_policy, &floor_level);
    if (app->last_nonzero_level_permille > cap) {
        app->last_nonzero_level_permille = cap;
    }
    if ((app->output_state == 1u) && (app->output_level_permille > cap)) {
        if ((cap == 0u) || (app->output.set_level_permille == NULL) ||
            !app->output.set_level_permille(app->output.context, cap)) {
            (void)sx_force_output_off(app);
        } else {
            app->output_level_permille = cap;
        }
    } else if ((app->output_state == 255u) || (app->output_level_permille == 65535u)) {
        (void)sx_force_output_off(app);
    }
}

static bool sx_apply_command(sx_app_core_t *app, const sx_command_t *command)
{
    uint16_t level;

    if ((app == NULL) || (command == NULL)) {
        return false;
    }

    switch (command->operation_code) {
    case SX_OP_SET_OUTPUT:
        if (command->value == 0u) {
            return sx_force_output_off(app);
        }
        level = app->last_nonzero_level_permille;
        if (level == 0u) {
            level = 1000u;
        }
        if (app->policy_valid) {
            uint16_t floor_level;
            uint16_t cap = sx_policy_level_cap(&app->active_policy, &floor_level);
            if (level > cap) {
                level = cap;
            }
            if (level < floor_level) {
                level = floor_level;
            }
            if (level == 0u) {
                return false; /* Policy leaves no permitted non-zero level. */
            }
        }
        if ((app->output.set_level_permille == NULL) ||
            !app->output.set_level_permille(app->output.context, level)) {
            return false;
        }
        app->output_state = 1u;
        app->output_level_permille = level;
        return true;

    case SX_OP_SET_LEVEL:
        if (command->value == 0u) {
            return sx_force_output_off(app);
        }
        if ((app->output.set_level_permille == NULL) ||
            !app->output.set_level_permille(app->output.context, command->value)) {
            return false;
        }
        app->last_nonzero_level_permille = command->value;
        app->output_state = 1u;
        app->output_level_permille = command->value;
        return true;

    case SX_OP_GET_STATUS:
        return true;

    default:
        return false;
    }
}

sx_app_result_t sx_app_process_envelope(sx_app_core_t *app,
                                        const uint8_t *envelope, size_t envelope_len,
                                        uint32_t now_ms)
{
    sx_envelope_view_t view;
    sx_envelope_error_t parse_error;
    sx_command_t command;
    sx_policy_v1_t new_policy;
    uint8_t key[SX_DEVICE_KEY_SIZE];
    sx_replay_result_t replay_result;

    if (app != NULL) {
        app->current_message_type = 0u;
        (void)memset(app->current_message_id, 0, sizeof(app->current_message_id));
        app->current_sequence = 0u;
        app->current_operation_code = 0u;
        app->current_request_authenticated = false;
        app->current_ack_required = false;
    }

    if ((app == NULL) || (envelope == NULL)) {
        return sx_result(app, SX_APP_RESULT_FRAME_INVALID, 0u);
    }
    if (!app->storage_ready || !app->replay_guard.ready) {
        sx_force_output_off(app);
        return sx_result(app, SX_APP_RESULT_STORAGE_UNAVAILABLE, 0u);
    }
    if (!sx_envelope_parse(envelope, envelope_len, app->device_id, &view, &parse_error)) {
        if (parse_error == SX_ENVELOPE_ERR_DEVICE_ID) {
            return sx_result(app, SX_APP_RESULT_DEVICE_MISMATCH, 0u);
        }
        if (parse_error == SX_ENVELOPE_ERR_KEY_ID) {
            return sx_result(app, SX_APP_RESULT_KEY_UNKNOWN, 0u);
        }
        if ((parse_error == SX_ENVELOPE_ERR_LENGTH) || (parse_error == SX_ENVELOPE_ERR_PAYLOAD_LENGTH)) {
            return sx_result(app, SX_APP_RESULT_LENGTH_INVALID, 0u);
        }
        return sx_result(app, SX_APP_RESULT_FRAME_INVALID, 0u);
    }

    app->current_message_type = view.message_type;
    (void)memcpy(app->current_message_id, view.message_id, SX_SIZE_MESSAGE_ID);
    app->current_sequence = view.sequence;
    app->current_operation_code = view.operation_code;

    if ((app->key_provider.get_key == NULL) ||
        !app->key_provider.get_key(app->key_provider.context, view.key_id, key)) {
        volatile uint8_t *wipe = key;
        size_t i;
        for (i = 0u; i < sizeof(key); ++i) {
            wipe[i] = 0u;
        }
        return sx_result(app, SX_APP_RESULT_KEY_UNKNOWN, 0u);
    }
    if ((app->crypto_provider.verify == NULL) ||
        (app->crypto_provider.verify(app->crypto_provider.context, key,
                                     view.authenticated_bytes, view.authenticated_length,
                                     view.tag) != 1)) {
        volatile uint8_t *wipe = key;
        size_t i;
        for (i = 0u; i < sizeof(key); ++i) {
            wipe[i] = 0u;
        }
        return sx_result(app, SX_APP_RESULT_HMAC_INVALID, 0u);
    }
    {
        volatile uint8_t *wipe = key;
        size_t i;
        for (i = 0u; i < sizeof(key); ++i) {
            wipe[i] = 0u;
        }
    }
    app->current_request_authenticated = true;

    if (view.message_type == SX_MSG_CMD) {
        if (!sx_command_decode(&view, &command, &parse_error)) {
            if (parse_error == SX_ENVELOPE_ERR_RANGE) {
                return sx_result(app, SX_APP_RESULT_PARAMETER_INVALID, 0u);
            }
            return sx_result(app,
                (view.operation_code == SX_OP_SET_OUTPUT) ||
                (view.operation_code == SX_OP_SET_LEVEL) ||
                (view.operation_code == SX_OP_GET_STATUS)
                    ? SX_APP_RESULT_PAYLOAD_INVALID : SX_APP_RESULT_UNKNOWN_COMMAND,
                0u);
        }
    } else if (view.message_type == SX_MSG_POLICY_UPDATE) {
        if (view.operation_code != SX_OP_POLICY_UPDATE) {
            return sx_result(app, SX_APP_RESULT_UNKNOWN_COMMAND, 0u);
        }
        if (!sx_policy_v1_decode(view.payload, view.payload_len,
                                 app->policy_valid ? app->active_policy.version : 0u,
                                 &new_policy, &parse_error)) {
            return sx_result(app,
                (parse_error == SX_ENVELOPE_ERR_POLICY_VERSION)
                    ? SX_APP_RESULT_POLICY_VERSION_INVALID
                    : SX_APP_RESULT_PARAMETER_INVALID,
                0u);
        }
    } else {
        return sx_result(app, SX_APP_RESULT_FRAME_INVALID, 0u);
    }

    /* A schema-valid authenticated message consumes its sequence even if policy denies it. */
    replay_result = sx_replay_guard_consume(&app->replay_guard, view.sequence);
    if (replay_result == SX_REPLAY_REJECTED) {
        return sx_result(app, SX_APP_RESULT_REPLAY, 0u);
    }
    if (replay_result != SX_REPLAY_ACCEPTED) {
        app->storage_ready = false;
        sx_force_output_off(app);
        return sx_result(app, SX_APP_RESULT_PERSISTENCE_FAILED, 0u);
    }

    app->current_ack_required = true;
    if (view.message_type == SX_MSG_POLICY_UPDATE) {
        if ((app->policy_store.commit == NULL) ||
            !app->policy_store.commit(app->policy_store.context, &new_policy)) {
            /* Contract 3.9: a failed update keeps the previous policy active. */
            return sx_result(app, SX_APP_RESULT_PERSISTENCE_FAILED, 0u);
        }
        app->active_policy = new_policy;
        app->policy_valid = true;
        sx_enforce_policy_on_output(app);
        return sx_result(app, SX_APP_RESULT_SUCCESS, 1u);
    }

    if ((command.operation_code != SX_OP_GET_STATUS) &&
        (!app->link_seen || !app->link_online ||
         ((uint32_t)(now_ms - app->last_link_status_ms) > SX_LINK_TIMEOUT_MS))) {
        sx_force_output_off(app);
        return sx_result(app, SX_APP_RESULT_LINK_OFFLINE, 0u);
    }

    if (!app->policy_valid) {
        /* Contract allows authenticated GET_STATUS while policy is absent; actuation stays OFF. */
        if (command.operation_code == SX_OP_GET_STATUS) {
            return sx_result(app, SX_APP_RESULT_SUCCESS, 1u);
        }
        return sx_result(app, SX_APP_RESULT_SAFE_MODE, 0u);
    }

    if (!sx_policy_allows_command(&app->active_policy, &command)) {
        return sx_result(app, SX_APP_RESULT_COMMAND_DENIED, 0u);
    }

    if (command.operation_code != SX_OP_GET_STATUS) {
        if ((app->rate_limit_allow == NULL) ||
            !app->rate_limit_allow(app->rate_limit_context, now_ms,
                                   app->active_policy.max_commands_per_second)) {
            return sx_result(app, SX_APP_RESULT_RATE_LIMITED, 0u);
        }
    }

    if (!sx_apply_command(app, &command)) {
        (void)sx_force_output_off(app);
        return sx_result(app, SX_APP_RESULT_EXECUTION_FAILED, 2u);
    }
    return sx_result(app, SX_APP_RESULT_SUCCESS, 1u);
}

void sx_app_process_link_status(sx_app_core_t *app, const uint8_t payload[7],
                                uint32_t now_ms)
{
    if ((app == NULL) || (payload == NULL)) {
        return;
    }

    if ((payload[0] > 1u) || (payload[1] > 1u) || (payload[2] != 0u)) {
        bool was_online = app->link_seen && app->link_online;
        app->link_online = false;
        if (was_online) sx_app_emit_link_lost_once(app);
        sx_force_output_off(app);
        return;
    }

    {
        bool was_online = app->link_seen && app->link_online;
        app->link_seen = true;
        app->link_online = (payload[0] == 1u) && (payload[1] == 1u);
        app->last_link_status_ms = now_ms;
        if (app->link_online) {
            app->link_lost_event_reported = false;
        } else if (was_online) {
            sx_app_emit_link_lost_once(app);
        }
    }
    if (!app->link_online) {
        sx_force_output_off(app);
    }
}

void sx_app_tick(sx_app_core_t *app, uint32_t now_ms)
{
    if (app == NULL) {
        return;
    }
    if (app->link_seen && app->link_online &&
        ((uint32_t)(now_ms - app->last_link_status_ms) > SX_LINK_TIMEOUT_MS)) {
        app->link_online = false;
        sx_app_emit_link_lost_once(app);
    }
    bool must_be_off = !app->link_seen ||
        ((uint32_t)(now_ms - app->last_link_status_ms) > SX_LINK_TIMEOUT_MS) ||
        !app->link_online ||
        !app->storage_ready || !app->replay_guard.ready;

    /* Edge-triggered: do not hammer the GPIOs every loop once the output is known OFF.
     * An unknown state (255 / 65535) after a failed force-off is retried each tick. */
    if (must_be_off && ((app->output_state != 0u) || (app->output_level_permille != 0u))) {
        (void)sx_force_output_off(app);
    }
}
