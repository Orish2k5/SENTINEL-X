# CubeMX peripheral configuration baseline — NUCLEO-F411RE

Status: configuration proposal for first bring-up. Confirm the exact board marking/revision and the live CubeMX pinout before wiring.

## 1. Device and project

- Board: `NUCLEO-F411RE`.
- MCU: `STM32F411RET6`.
- Language/toolchain: C / STM32CubeIDE ARM GNU toolchain.
- Project root: repository `firmware/stm32/`.
- Generate `main.c`, `main.h`, `gpio.c/.h`, `i2c.c/.h`, `tim.c/.h`, `usart.c/.h` in the existing project root. Never create a nested `Core/Core` layout.

## 2. Clock proposal

For the first build, use the internal HSI clock path to avoid assuming which HSE option is fitted/bridged on the specific Nucleo board revision:

- HSI: enabled (16 MHz).
- PLL source: HSI.
- PLLM=16, PLLN=336, PLLP=4, PLLQ=7.
- SYSCLK=84 MHz; AHB prescaler=1; APB1 prescaler=2; APB2 prescaler=1.
- Let CubeMX calculate Flash latency and peripheral clock parameters for the selected MCU/package.

This is a proposed 84 MHz clock tree, not yet checked against the team's physical board. The NUCLEO-F411RE user manual documents HSE behavior differences by MB1136 board revision; inspect the sticker before switching to HSE from ST-LINK MCO or an external crystal.

## 3. Pin assignment

| MCU pin | CubeMX function | Project use | Initial state |
|---|---|---|---|
| PB0 | TIM3_CH3 (AF2) | TB6612 PWMA | Compare = 0 |
| PA0 | GPIO_Output | TB6612 AIN1 | LOW |
| PA1 | GPIO_Output | TB6612 AIN2 | LOW |
| PC0 | GPIO_Output | TB6612 STBY | LOW |
| PB6 | USART1_TX (AF7) | UART to ESP32-S3 | AF output |
| PB7 | USART1_RX (AF7) | UART from ESP32-S3 | AF input |
| PB8 | I2C1_SCL (AF4) | AT24C256 SCL | AF open-drain |
| PB9 | I2C1_SDA (AF4) | AT24C256 SDA | AF open-drain |

The selected pins are mutually distinct. PB8/PB9 are also the Nucleo Arduino D15/D14 I2C1 pins. If using the alternate A4/A5 header mapping, inspect the solder-bridge settings in UM1724 Table 10; do not assume the default bridges route PB8/PB9 to A4/A5.

## 4. TIM3 PWM CH3

- PB0: TIM3 Channel 3, PWM Generation CH3.
- PWM mode: PWM mode 1.
- Polarity: active high.
- Initial pulse/CCR: 0.
- Bring-up proposal: PSC=83, ARR=999 for 1 kHz **only if** the measured/configured TIM3 timer clock is 84 MHz.
- Formula: `fPWM = TIM3CLK / ((PSC + 1) * (ARR + 1))`.
- Do not change to an operational motor frequency until the actual motor and driver module are tested.

## 5. USART1

- Mode: asynchronous.
- TX=PB6, RX=PB7.
- Baud=115200, data=8, parity=None, stop=1, flow control=None, oversampling=16.
- Enable USART1 global interrupt in NVIC.
- The v0.2 adapter uses one-byte interrupt receive and foreground parsing. Do not run HMAC, EEPROM writes or motor actions inside HAL callbacks.

## 6. I2C1 / AT24C256

- SCL=PB8, SDA=PB9.
- Standard mode 100 kHz for first bring-up.
- 7-bit device address default `0x50` only when A2/A1/A0 are all low. Inspect the purchased module's address straps.
- EEPROM word address size: 16-bit.
- The v0.2 HAL adapter expects the HAL 7-bit address shifted left internally; pass `0x50`, not `0xA0`, to `SX_Platform_AT24C256_Init`.
- Confirm the module's VCC and pull-up rail. Direct connection to STM32 requires I2C lines pulled up to 3.3 V; avoid a 5 V pull-up on SDA/SCL.
- Check whether the module already contains pull-up resistors before adding more.

## 7. GPIO output initialization

- PA0, PA1, PC0 are push-pull outputs, no internal pull, low speed, initial output level LOW.
- PB0 is the timer alternate-function pin after GPIO init; CCR remains 0 until the motor adapter is initialized.
- Add an external pull-down on TB6612 STBY so the driver remains disabled while MCU pins are reset/high-impedance. Keep motor VM disconnected during first firmware tests.

## 8. Other project pins

The current design also proposes a TFT on SPI2 (PB13/PB14/PB15 plus control pins), buttons/LEDs and buzzer. Those pins are not initialized by this add-on. Add them only after the core pinout above is conflict-checked in CubeMX. The Modbus RS485 relay is a later extension and is not assigned here.

## 9. Generated files vs SENTINEL-X files

CubeMX generates the HAL application files (`main.*`, `gpio.*`, `i2c.*`, `tim.*`, `usart.*`, startup and HAL configuration). SENTINEL-X contributes only its `sx_*.c/.h` files. `tests/mock_hal` must never be added to the target include path.

## 10. Reference documents

- ST UM1724, STM32 Nucleo-64 boards, especially Table 16 (NUCLEO-F411RE Arduino pin mapping), Table 10 (solder bridges), and Section 7.9 (HSE variants): https://www.st.com/resource/en/user_manual/dm00105823.pdf
- STM32F411xC/xE datasheet, alternate-function mapping: https://www.st.com/resource/en/datasheet/stm32f411vc.pdf
- Microchip AT24C256C datasheet, page-write and timing specifications: https://ww1.microchip.com/downloads/aemDocuments/documents/MPD/ProductDocuments/DataSheets/AT24C256C-I2C-Compatible-Two-Wire-Serial-EEPROM-256-Kbit-32768x8-Data-Sheet-DS20006042.pdf
- Toshiba TB6612FNG datasheet: https://toshiba-semicon-storage.com/info/TB6612FNG_datasheet_en_20141001.pdf?did=10660&prodName=TB6612FNG
