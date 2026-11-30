# NUCLEO-F411RE first wiring checklist

Do not connect the motor supply during the first firmware build.

## TB6612 channel A

| TB6612 signal | Connect to | Notes |
|---|---|---|
| PWMA | NUCLEO PB0 / TIM3_CH3 | PWM output; starts at 0 |
| AIN1 | NUCLEO PA0 | GPIO output, default LOW |
| AIN2 | NUCLEO PA1 | GPIO output, default LOW |
| STBY | NUCLEO PC0 | GPIO output, default LOW; add external pull-down |
| VCC | regulated 3.3 V logic | Verify module pinout |
| VM | motor supply | Keep disconnected until logic tests pass |
| GND | common GND | Join logic and motor grounds per driver reference |
| AO1/AO2 | DC motor terminals | Only one motor on channel A in this MVP |

Do not power the motor from an STM32 GPIO or the Nucleo 3.3 V pin. Check motor stall current against the actual TB6612 breakout/thermal limits before applying VM.

## AT24C256

| EEPROM signal | Connect to | Notes |
|---|---|---|
| SCL | NUCLEO PB8 / I2C1_SCL | 100 kHz first |
| SDA | NUCLEO PB9 / I2C1_SDA | 3.3 V pull-up |
| VCC | verified module supply | Confirm whether board accepts 3.3 V |
| GND | NUCLEO GND | Common ground |
| A0/A1/A2 | GND for address 0x50 | Verify actual module straps |
| WP | GND for write-enabled test | Check module schematic/label |

## ESP32-S3 UART

- NUCLEO PB6 USART1_TX -> ESP32-S3 UART RX.
- NUCLEO PB7 USART1_RX <- ESP32-S3 UART TX.
- Common GND.
- Both sides must use 3.3 V logic; do not connect 5 V UART logic.
- UART parameters: 115200, 8N1.

## Power-up order

1. Keep TB6612 VM disconnected.
2. Power NUCLEO over USB and verify no unexpected heat/current.
3. Check STBY is LOW, AIN1/AIN2 are LOW and PB0 PWM is 0 with a meter/logic analyzer/scope.
4. Probe EEPROM at the actual strapped address; test read/write only after backup/blank-memory authorization.
5. Test UART with motor supply still disconnected.
6. Only after all logic checks, connect a current-limited motor supply and test the motor with a mechanical restraint/clear area.
