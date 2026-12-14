#include "sx_rate_limiter.h"

#include <stddef.h>
#include <string.h>

static uint32_t sx_rate_limiter_capacity(uint16_t rate_per_second)
{
    return (uint32_t)rate_per_second * SX_RATE_LIMITER_TOKEN_SCALE;
}

void sx_rate_limiter_init(sx_rate_limiter_t *limiter)
{
    if (limiter != NULL) {
        (void)memset(limiter, 0, sizeof(*limiter));
    }
}

bool sx_rate_limiter_allow(sx_rate_limiter_t *limiter,
                           uint32_t now_ms,
                           uint16_t max_commands_per_second)
{
    uint32_t old_capacity;
    uint32_t new_capacity;

    if ((limiter == NULL) ||
        (max_commands_per_second < SX_RATE_LIMITER_MIN_RATE_PER_SECOND) ||
        (max_commands_per_second > SX_RATE_LIMITER_MAX_RATE_PER_SECOND)) {
        return false;
    }

    new_capacity = sx_rate_limiter_capacity(max_commands_per_second);

    if (!limiter->initialized) {
        limiter->tokens_milli = new_capacity;
        limiter->last_refill_ms = now_ms;
        limiter->configured_rate_per_second = max_commands_per_second;
        limiter->initialized = true;
    } else {
        /* Unsigned subtraction intentionally handles one uint32_t tick rollover. */
        const uint32_t elapsed_ms = (uint32_t)(now_ms - limiter->last_refill_ms);
        const uint64_t refill_milli =
            (uint64_t)elapsed_ms * (uint64_t)limiter->configured_rate_per_second;
        uint64_t refilled_tokens;

        old_capacity = sx_rate_limiter_capacity(limiter->configured_rate_per_second);
        refilled_tokens = (uint64_t)limiter->tokens_milli + refill_milli;
        if (refilled_tokens > old_capacity) {
            refilled_tokens = old_capacity;
        }
        limiter->tokens_milli = (uint32_t)refilled_tokens;
        limiter->last_refill_ms = now_ms;

        if (max_commands_per_second != limiter->configured_rate_per_second) {
            /*
             * A policy change never grants a free burst. Preserve the current
             * balance, clamp it if capacity shrinks, then use the new refill rate.
             */
            if (limiter->tokens_milli > new_capacity) {
                limiter->tokens_milli = new_capacity;
            }
            limiter->configured_rate_per_second = max_commands_per_second;
        }
    }

    if (limiter->tokens_milli < SX_RATE_LIMITER_TOKEN_SCALE) {
        return false;
    }

    limiter->tokens_milli -= SX_RATE_LIMITER_TOKEN_SCALE;
    return true;
}
