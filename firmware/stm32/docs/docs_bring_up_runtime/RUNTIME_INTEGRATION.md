# Runtime integration — CubeMX-generated main.c

## Required CubeMX init order

1. `HAL_Init()`
2. `SX_Runtime_EarlySafeInit()` immediately after HAL init
3. `SystemClock_Config()`
4. `MX_GPIO_Init()`
5. `MX_I2C1_Init()`
6. `MX_USART1_UART_Init()`
7. `MX_TIM3_Init()`
8. `SX_Runtime_Init()`
9. In the foreground `while (1)`, call `SX_Runtime_Process()`

`SX_Runtime_Init()` initializes PWM/motor in the disabled state, probes AT24C256, binds the storage interfaces, initializes Application Core and starts USART1 RX only if the inbound sequence journal is valid.

## Expected initialization outcomes

- `SX_RUNTIME_OK`: EEPROM inbound sequence journal was loaded and the UART receiver started. This does **not** mean actuator commands are authorized; the key provider and rate limiter still deny commands in v0.2, and policy may not yet be provisioned.
- `SX_RUNTIME_ERR_EEPROM_PROBE`: I2C device did not ACK/configure.
- `SX_RUNTIME_ERR_SEQUENCE_STORE_UNPROVISIONED_OR_INVALID`: EEPROM was blank, partially written, or had no valid inbound sequence journal. The code intentionally does not provision automatically.
- Other errors: motor/timer or UART RX initialization failed.

On any non-OK status, the example main loop keeps the driver in the safe state. Do not work around this by setting sequence counters in RAM or embedding the public HMAC test key.

## Factory commissioning remains a separate task

Before normal App Core startup, the AT24C256 must receive a one-time authorized factory provisioning operation. The v0.2 package has `SX_Platform_AT24C256_ProvisionBlankDevice()` but no authenticated commissioning workflow. Do not call it unconditionally from boot. A controlled physical service procedure and production key provisioning must be designed separately.
