# SENTINEL-X CubeIDE Bring-up Add-on v0.1

This add-on prepares the v0.2 firmware for the first STM32CubeMX/CubeIDE project integration.

## Included

- `sx_runtime.h/.c`: startup wrapper around v0.2 motor, EEPROM, application and UART adapter modules.
- `CUBEIDE_MAIN_INSERTS.md`: code snippets to merge into CubeMX-generated `main.c` (documentation only; not compiled).
- `CUBEMX_PERIPHERAL_CONFIG.md`: exact pin/peripheral configuration baseline.
- `BOARD_WIRING_CHECKLIST.md`: wiring and pre-power checks.
- `check_runtime_syntax.sh`: syntax-only check against mock declarations.

## Important boundaries

- This is not a generated CubeIDE project and does not contain a valid `.ioc` file.
- It does not replace CubeMX-generated `main.c`, `main.h`, `i2c.c/.h`, `tim.c/.h`, `usart.c/.h`, HAL or startup files.
- `SX_Runtime_Init()` deliberately does not provision blank EEPROM, install a device key, or enable rate limiting. It only starts UART RX after a valid inbound sequence journal has loaded.
- A blank/corrupt sequence journal causes a safe initialization failure; UART RX is not started in that case.
- Even after sequence storage is provisioned, the current v0.2 key provider and rate limiter deny commands by design. Actuator commands remain unavailable until controlled provisioning and rate-limiter implementation are completed.
- Host syntax check is not a target build and does not test hardware.

## Local syntax check

Run `bash scripts/check_runtime_syntax.sh` from this package. This only verifies C declarations against mock headers.

## Apply

Run `apply_to_repo.ps1 -RepositoryPath <repo-root>` from PowerShell while on a feature branch created from `develop`.
