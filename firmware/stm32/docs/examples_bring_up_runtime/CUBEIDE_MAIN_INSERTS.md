# Code snippets to merge into CubeMX-generated `Core/Src/main.c`

This file is documentation, not a translation unit. Do **not** copy it into `Core/Src` as a `.c` file.
Do not replace the complete CubeMX-generated `main.c`.

## 1. Includes

Add these includes inside `/* USER CODE BEGIN Includes */`:

```c
#include "sx_runtime.h"
#include "sx_stm32_adapter.h"
```

## 2. Early safe state

CubeMX-generated STM32F4 `main.c` normally calls `HAL_Init()` before `SystemClock_Config()`.
Add this call inside `/* USER CODE BEGIN Init */`, immediately after `HAL_Init()` and before
`SystemClock_Config()`:

```c
SX_Runtime_EarlySafeInit();
```

The TB6612 STBY input must also have an external pull-down so the driver remains disabled
while the MCU pins are high-impedance during reset/startup.

## 3. Runtime initialization

CubeMX must initialize the peripherals first. In `/* USER CODE BEGIN 2 */`, after these calls
have completed:

```c
MX_GPIO_Init();
MX_I2C1_Init();
MX_USART1_UART_Init();
MX_TIM3_Init();
```

add:

```c
if (SX_Runtime_Init() != SX_RUNTIME_OK) {
    SX_Runtime_ForceSafe();
    while (1) {
        SX_Runtime_ForceSafe();
        HAL_Delay(100U);
    }
}
```

If CubeMX generated a different order or names, adapt the placement to the actual generated
project. `SX_Runtime_Init()` must run only after GPIO, I2C1, USART1 and TIM3 are initialized.

## 4. Foreground processing

Inside the generated `while (1)` loop, call:

```c
SX_Runtime_Process();
```

Do not call this function from an interrupt callback.

## 5. UART callbacks

If the project does not already define these callbacks, add them inside
`/* USER CODE BEGIN 4 */`:

```c
void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart)
{
    SX_STM32_UartRxCompleteCallback(huart);
}

void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart)
{
    SX_STM32_UartErrorCallback(huart);
}
```

If CubeMX or another module already defines either callback, merge the adapter call into the
existing function. Never define the same HAL callback twice.

## 6. Required generated handles and headers

The generated project must provide:

- `I2C_HandleTypeDef hi2c1` via `i2c.c/.h`;
- `UART_HandleTypeDef huart1` via `usart.c/.h`;
- `TIM_HandleTypeDef htim3` via `tim.c/.h`;
- `stm32f4xx_hal.h` from the STM32CubeF4 HAL package.

The project must also compile the actual Mbed TLS implementation configured for SHA-256/HMAC.
The mock headers under `tests/mock_hal/` are for host syntax checks only and must not be added
to the STM32 target include path.

## 7. Important runtime limitation

The v0.2 key provider and rate limiter are deny-by-default. The EEPROM must be explicitly
commissioned through an approved factory procedure. A blank/invalid sequence journal causes
`SX_Runtime_Init()` to fail closed. `SX_RUNTIME_OK` means startup dependencies and the inbound
sequence journal passed initialization; it does **not** mean authenticated commands are enabled.
