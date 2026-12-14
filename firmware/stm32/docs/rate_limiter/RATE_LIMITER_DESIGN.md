# SENTINEL-X Rate Limiter – Design Note

## Scope

This change implements the existing `sx_rate_limit_allow_fn` callback without changing the application-core API, EnvelopeV1, protocol payloads, or actuator/output interfaces. It does not select or modify PWM, TB6612, Modbus, RS-485, relay channels, or output pin mapping.

## Algorithm

- Algorithm: token bucket, using integer fixed-point arithmetic.
- Policy input: `max_commands_per_second`, accepted range 1..20 (consistent with PolicyV1 validation).
- Bucket capacity: one second of configured allowance, i.e. `rate` whole tokens.
- Initial state: full bucket on first valid call after initialization.
- Refill: continuous at `rate` tokens per second.
- Cost: one token per callback request.
- Resolution: 1000 milli-tokens per token. Refill milli-tokens as `elapsed_ms * rate`; this avoids floating point.
- Tick arithmetic: unsigned 32-bit subtraction handles the HAL millisecond tick rollover.
- Invalid input: NULL limiter or rate outside 1..20 returns false (fail closed).

## Policy rate changes

Before applying a new rate, the bucket is refilled up to the current time using the old rate. The current token balance is then preserved, clamped to the new capacity if necessary, and subsequent refill uses the new rate. Increasing the rate does not create a free burst; decreasing the rate cannot leave more tokens than the new capacity.

## Integration point

The Application Core already calls its `rate_limit_allow` callback only for non-GET_STATUS commands after authentication, schema validation, sequence consumption, link checks, policy availability and policy allow-list validation. This patch preserves that pipeline and binds the callback to a static in-memory token bucket in `sx_platform_port_at24c256.c`.

## Reboot behavior and limitation

The bucket is volatile and starts full after MCU restart. It is a per-boot command-rate control, not a persistent anti-abuse counter. Anti-replay remains independently protected by the persistent sequence journal. If a future threat model requires rate limits to survive reboots, that should be designed as a separate persistence requirement with EEPROM wear and power-failure analysis.

## Tests

`tests/test_rate_limiter.c` covers initial burst, refill, fractional refill, capacity cap, rate decrease/increase, invalid rates, uint32 tick rollover, long idle, reinitialization and NULL input. The existing `run_host_tests.ps1` discovers this test and the new source automatically.

## Explicit exclusions

No output/actuator architecture decisions or source files are changed. Key provisioning remains deny-by-default. This implementation alone does not make the device ready to accept authenticated commands.
