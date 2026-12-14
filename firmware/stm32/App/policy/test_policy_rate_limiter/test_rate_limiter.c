#include "sx_rate_limiter.h"

#include <limits.h>
#include <stdio.h>

static unsigned int checks;
static unsigned int failures;

#define CHECK(condition) do { \
    checks++; \
    if (!(condition)) { \
        failures++; \
        (void)printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition); \
    } \
} while (0)

static void test_initial_burst_capacity(void)
{
    sx_rate_limiter_t limiter;
    unsigned int i;

    sx_rate_limiter_init(&limiter);
    for (i = 0u; i < 5u; ++i) {
        CHECK(sx_rate_limiter_allow(&limiter, 100u, 5u));
    }
    CHECK(!sx_rate_limiter_allow(&limiter, 100u, 5u));
}

static void test_fractional_refill(void)
{
    sx_rate_limiter_t limiter;
    unsigned int i;

    sx_rate_limiter_init(&limiter);
    for (i = 0u; i < 5u; ++i) {
        CHECK(sx_rate_limiter_allow(&limiter, 1000u, 5u));
    }
    CHECK(!sx_rate_limiter_allow(&limiter, 1000u, 5u));
    CHECK(!sx_rate_limiter_allow(&limiter, 1199u, 5u));
    CHECK(sx_rate_limiter_allow(&limiter, 1200u, 5u));
    CHECK(!sx_rate_limiter_allow(&limiter, 1200u, 5u));
    CHECK(sx_rate_limiter_allow(&limiter, 1400u, 5u));
}

static void test_refill_is_capped(void)
{
    sx_rate_limiter_t limiter;
    unsigned int i;

    sx_rate_limiter_init(&limiter);
    for (i = 0u; i < 5u; ++i) {
        CHECK(sx_rate_limiter_allow(&limiter, 0u, 5u));
    }
    CHECK(!sx_rate_limiter_allow(&limiter, 0u, 5u));
    for (i = 0u; i < 5u; ++i) {
        CHECK(sx_rate_limiter_allow(&limiter, 10000u, 5u));
    }
    CHECK(!sx_rate_limiter_allow(&limiter, 10000u, 5u));
}

static void test_rate_decrease_clamps_capacity(void)
{
    sx_rate_limiter_t limiter;

    sx_rate_limiter_init(&limiter);
    CHECK(sx_rate_limiter_allow(&limiter, 500u, 10u)); /* 9 tokens remain */

    /* Lowering the rate clamps the 9-token balance to the new 2-token capacity. */
    CHECK(sx_rate_limiter_allow(&limiter, 500u, 2u));
    CHECK(sx_rate_limiter_allow(&limiter, 500u, 2u));
    CHECK(!sx_rate_limiter_allow(&limiter, 500u, 2u));
    CHECK(sx_rate_limiter_allow(&limiter, 1000u, 2u));
}

static void test_rate_increase_does_not_grant_free_tokens(void)
{
    sx_rate_limiter_t limiter;

    sx_rate_limiter_init(&limiter);
    CHECK(sx_rate_limiter_allow(&limiter, 0u, 2u));

    /* One remaining token is preserved; increasing the capacity adds no tokens. */
    CHECK(sx_rate_limiter_allow(&limiter, 0u, 20u));
    CHECK(!sx_rate_limiter_allow(&limiter, 0u, 20u));
    CHECK(sx_rate_limiter_allow(&limiter, 50u, 20u));
}

static void test_invalid_rate_fails_closed(void)
{
    sx_rate_limiter_t limiter;

    sx_rate_limiter_init(&limiter);
    CHECK(!sx_rate_limiter_allow(&limiter, 0u, 0u));
    CHECK(!limiter.initialized);
    CHECK(!sx_rate_limiter_allow(&limiter, 0u, 21u));
    CHECK(!limiter.initialized);
    CHECK(sx_rate_limiter_allow(&limiter, 0u, 1u));
}

static void test_tick_rollover(void)
{
    sx_rate_limiter_t limiter;
    unsigned int i;
    const uint32_t start = UINT32_MAX - 99u;

    sx_rate_limiter_init(&limiter);
    for (i = 0u; i < 5u; ++i) {
        CHECK(sx_rate_limiter_allow(&limiter, start, 5u));
    }
    CHECK(!sx_rate_limiter_allow(&limiter, start, 5u));
    CHECK(sx_rate_limiter_allow(&limiter, 100u, 5u)); /* 200 ms elapsed */
}

static void test_long_idle_and_reinitialization(void)
{
    sx_rate_limiter_t limiter;
    unsigned int i;

    sx_rate_limiter_init(&limiter);
    for (i = 0u; i < 3u; ++i) {
        CHECK(sx_rate_limiter_allow(&limiter, 10u, 3u));
    }
    CHECK(!sx_rate_limiter_allow(&limiter, 10u, 3u));
    CHECK(sx_rate_limiter_allow(&limiter, 100000u, 3u));
    CHECK(sx_rate_limiter_allow(&limiter, 100000u, 3u));
    CHECK(sx_rate_limiter_allow(&limiter, 100000u, 3u));
    CHECK(!sx_rate_limiter_allow(&limiter, 100000u, 3u));

    sx_rate_limiter_init(&limiter);
    CHECK(sx_rate_limiter_allow(&limiter, 100000u, 3u));
}

static void test_null_limiter_fails_closed(void)
{
    CHECK(!sx_rate_limiter_allow(NULL, 0u, 5u));
}

int main(void)
{
    test_initial_burst_capacity();
    test_fractional_refill();
    test_refill_is_capped();
    test_rate_decrease_clamps_capacity();
    test_rate_increase_does_not_grant_free_tokens();
    test_invalid_rate_fails_closed();
    test_tick_rollover();
    test_long_idle_and_reinitialization();
    test_null_limiter_fails_closed();

    (void)printf("Rate limiter tests: %u checks, %u failures\n", checks, failures);
    return failures == 0u ? 0 : 1;
}
