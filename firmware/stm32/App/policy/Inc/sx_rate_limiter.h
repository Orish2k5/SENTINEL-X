#ifndef SX_RATE_LIMITER_H
#define SX_RATE_LIMITER_H

#include <stdbool.h>
#include <stdint.h>

/* PolicyV1 defines max_commands_per_second in the inclusive range 1..20. */
#define SX_RATE_LIMITER_MIN_RATE_PER_SECOND 1u
#define SX_RATE_LIMITER_MAX_RATE_PER_SECOND 20u

/* One whole token is represented by 1000 milli-tokens. */
#define SX_RATE_LIMITER_TOKEN_SCALE 1000u

typedef struct {
    uint32_t tokens_milli;
    uint32_t last_refill_ms;
    uint16_t configured_rate_per_second;
    bool initialized;
} sx_rate_limiter_t;

/* Reset the in-memory bucket. The first valid allow() call starts it full. */
void sx_rate_limiter_init(sx_rate_limiter_t *limiter);

/*
 * Consume one token when available.
 *
 * Bucket capacity and initial burst are max_commands_per_second tokens.
 * Tokens refill continuously at max_commands_per_second tokens/second.
 * Tick arithmetic is rollover-safe for the uint32_t millisecond clock.
 * Invalid rates and a NULL limiter fail closed.
 */
bool sx_rate_limiter_allow(sx_rate_limiter_t *limiter,
                           uint32_t now_ms,
                           uint16_t max_commands_per_second);

#endif /* SX_RATE_LIMITER_H */
