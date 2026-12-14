# ADR-001 — Primary actuator baseline for SENTINEL-X

- **Status:** Proposed — pending team approval and bench verification
- **Date:** 2026-12-14
- **Scope:** STM32F411RE firmware, Envelope command profile, RS-485/Modbus actuator interface
- **Related documents:** Blueprint_SENTINEL-X_v1.1; INTERFACE_CONTRACTS_v1.0.md; Sentinel-Xv1.docx; Linh kiện & Github files structure.docx

## 1. Context

The current repository and project documents are not fully aligned:

1. Blueprint v1.1 describes a low-voltage PWM demo output on PB0/TIM3_CH3 as the baseline and describes Modbus RTU/RS-485 as an extension after P0.
2. INTERFACE_CONTRACTS_v1.0 defines one logical PWM output (`output_id=1` / `channel_id=1`), includes `SET_LEVEL`, and also puts Modbus in an extension section after P0.
3. The later group design document, `Sentinel-Xv1.docx`, describes the 4-channel Modbus RTU relay as the primary actuator and TB6612FNG plus DC motor as optional extension hardware.
4. The component document describes a 4-channel relay module, but its copied manual/examples contain inconsistencies: it documents 9600 8N1 and default slave address 255, while Interface Contracts v1.0 specifies 9600 8E1 and slave ID 1. The examples use Modbus function 0x05/0x0F for relay control while the existing contract lists 0x03/0x06. Some examples enumerate relay addresses 0x0000–0x0007 (eight positions) although the purchased module is described as 4-channel.

The current STM32 output adapter is implemented around TB6612FNG and TIM3_CH3. No Modbus relay or RS-485 driver is currently implemented in the STM32 BSP.

## 2. Proposed decision

1. Adopt the Modbus RTU 4-channel relay module as the **primary physical actuator** for the project demo, consistent with the later group design document.
2. Keep TB6612FNG and the DC motor as optional extension hardware. Do not treat the current TB6612 driver as the P0 actuator implementation.
3. For the first verified local-control milestone (P0 vertical slice), expose **one logical output only**: `output_id=1`, mapped to physical relay channel 1. Keep physical channels 2–4 unused until multi-channel command and status semantics are agreed and tested. This keeps the first actuator integration small and preserves the existing two-byte `SET_OUTPUT` payload shape.
4. Keep the Envelope binary layout, HMAC-SHA-256 coverage, UART framing and CRC unchanged for this first actuator profile. Record the semantic/profile change in a new contract revision and ADR; do not silently edit v1.0 in place.
5. In the relay profile, `SET_OUTPUT(output_id=1, state=0|1)` is supported. `SET_LEVEL` is unsupported for a discrete relay actuator and must be rejected explicitly; it must not be silently translated into PWM or relay timing behavior.
6. ACK/STATUS shall report the actual state of logical output 1 only after the relay operation has been acknowledged/read back according to the verified module protocol. The PWM level field must be documented as not applicable for the relay profile (use an explicit sentinel only after updating the contract semantics); do not report a fabricated PWM level.
7. The Modbus physical parameters are **TBD until the exact module is bench-verified**. Do not hard-code parity, slave address, function code, register/coil map or channel count based solely on conflicting document examples.

## 3. Hardware facts to verify before implementing the driver

Record and verify all of the following against the exact purchased board and a low-voltage test setup:

- Exact product/model and whether the board exposes four or eight controllable relay channels.
- Physical interface selected: RS-485 through the UART-to-RS-485 converter, as intended by the group architecture.
- TTL-side signal voltage and common-ground requirements; confirm 3.3 V compatibility before connecting STM32 pins.
- Baud rate, data bits, parity, stop bits and timeout.
- Slave address and whether changing it is persistent across power cycles.
- Supported Modbus function codes and exact coil/register addresses and values for ON/OFF.
- Response/exception behavior and a reliable way to read back actual relay state.
- Power-up/default relay state and which contact (NO/NC) is used for the low-voltage demo load.

The copied component document is a useful lead, not sufficient proof of the final bus settings. Use a USB-to-RS-485 adapter and a low-voltage test load to verify the module independently before attaching it to the STM32. Do not connect unknown or mains-voltage loads during bring-up.

## 4. Firmware impact

### Retain

- `EnvelopeV1` fixed header and HMAC-SHA-256 tag calculation.
- UART frame SOF/length/CRC format between ESP32-S3 and STM32.
- Existing `SET_OUTPUT` operation code and two-byte payload shape for the first output.
- Existing sequence, policy and fail-closed ordering, subject to test coverage.

### Change or add

- Add RS-485 half-duplex transport support (including DE/RE direction control if required by the actual converter).
- Implement a Modbus RTU client/driver under the existing `BSP/rs485` and `BSP/modbus_relay` areas.
- Add a relay output adapter implementing the existing application output interface.
- Replace the TB6612-specific safe-output path in the mandatory runtime with a relay-safe initialization path. Retain TB6612 code only as an optional build/profile if desired.
- Define safe behavior when relay communication times out, returns an exception, or readback disagrees with the requested state. The MCU must not claim `COMPLETED` without reliable confirmation; use `UNKNOWN/INDETERMINATE` where the contract requires it.
- Preserve fail-closed startup behavior. Confirm the relay board's electrical default state and establish OFF before accepting commands.

### Out of scope for this first actuator milestone

- Independent control of all four relay channels.
- PWM `SET_LEVEL` control through a relay.
- TB6612/DC motor integration.
- Final TFT/LED/buzzer/button services.

Multi-channel control should be a subsequent contract change with explicit per-channel authorization/policy, ACK correlation, status representation and test vectors.

## 5. Required tests and acceptance evidence

1. Unit tests for Modbus RTU CRC, frame encoding/decoding, response matching, exception responses and invalid lengths.
2. Driver tests for correct slave address, function code and channel mapping after bench verification.
3. Negative tests: wrong slave address, unsupported function, malformed response, bad CRC, timeout, no response, exception response and readback mismatch.
4. Safe-state tests: relay OFF on startup, no automatic re-energization after link recovery, and no false `COMPLETED` ACK after ambiguous execution.
5. Hardware evidence on the actual NUCLEO-F411RE and purchased relay module, including UART configuration, bus wiring, observed response bytes and output-state readback.
6. Regression tests for Envelope/HMAC, replay guard, sequence persistence, policy and rate limiting.

## 6. Consequences

### Benefits

- Aligns the firmware actuator target with the later group hardware architecture.
- Avoids implementing a PWM driver as the main path when the selected hardware is a discrete relay module.
- Keeps the first implementation narrow by controlling one logical output before expanding to four channels.
- Avoids guessing Modbus settings from inconsistent copied examples.

### Costs and limitations

- The current TB6612 runtime adapter must be refactored or isolated as an optional profile.
- The interface contract must be revised and test vectors updated before implementation is merged.
- One-channel P0 does not demonstrate independent control of all four relays; that requires a later protocol/profile extension.
- Modbus configuration remains blocked until bench verification of the exact module.

## 7. Approval checklist

- [ ] Project lead and STM32/ESP32/Edge owners approve Modbus 4CH as the primary actuator.
- [ ] Team accepts channel 1 only for the first P0 vertical slice.
- [ ] Team accepts `SET_LEVEL` as unsupported in the relay profile.
- [ ] Exact relay model and Modbus parameters are verified on the bench.
- [ ] `INTERFACE_CONTRACTS_v1.1.md` (or an explicitly approved equivalent revision) and test vectors are updated.
- [ ] STM32 implementation and hardware tests are reviewed before merging to `develop`.
