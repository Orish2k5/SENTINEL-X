# SENTINEL-X — GĐ8A: ESP32-S3 UART Bridge Core

## Phạm vi

Đây là phần lõi portable của GĐ8A. Mục tiêu là thống nhất và kiểm thử logic UART/Envelope trước khi gắn driver phần cứng ESP-IDF.

Đã bao gồm:

- UART framing v1: SOF `A5 5A`, frame type, length uint16 big-endian, payload, CRC-16/CCITT-FALSE.
- Parser kiểm tra frame type, length và CRC trước khi trả payload.
- Encoder để ESP32 gửi `LINK_STATUS` về STM32.
- Structural validation của EnvelopeV1, đối chiếu device ID 16 byte zero-padded và phân loại hướng bản tin.
- Không sửa hoặc tái tạo Envelope bytes.
- Không chứa Device Key và không thực hiện HMAC verification/signing.
- Host test độc lập với ESP-IDF.

Chưa bao gồm trong GĐ8A:

- ESP-IDF UART driver/task, GPIO pin mapping thực tế.
- Wi-Fi, MQTT, TLS CA/broker configuration.
- Board-level build, flash hoặc kiểm thử dây UART thật.

Repo `firmware/esp32/README.md` hiện ghi ESP-IDF toolchain version chưa được nhóm lựa chọn. Vì thế package này không áp đặt version ESP-IDF hoặc chọn GPIO UART mặc định.

## Cấu trúc

```text
firmware/esp32/components/uart_bridge/
  CMakeLists.txt
  include/
    sx_uart_frame.h
    sx_bridge_core.h
  src/
    sx_uart_frame.c
    sx_bridge_core.c
firmware/esp32/tests/
  test_uart_bridge_core.c
  run_host_tests.ps1
  run_host_tests.sh
```

## Cách chạy test trên Windows

Yêu cầu GCC (MinGW-w64/MSYS2) có trong PATH:

```powershell
cd .\firmware\esp32\tests
.\run_host_tests.ps1
```

Hoặc trong môi trường có `gcc` và shell POSIX:

```bash
cd firmware/esp32/tests
./run_host_tests.sh
```

## API chính

### UART frame

- `sx_uart_frame_encode(...)`: đóng gói `AUTH_ENVELOPE` hoặc `LINK_STATUS`.
- `sx_uart_parser_init(...)`: khởi tạo parser.
- `sx_uart_parser_feed(...)`: feed từng byte; chỉ trả `SX_UART_PARSE_COMPLETE` khi đủ frame và CRC hợp lệ.
- `sx_crc16_ccitt_false(...)`: CRC-16/CCITT-FALSE; vector `123456789` phải ra `0x29B1`.

### Envelope bridge policy

- `sx_bridge_validate_envelope(...)`: kiểm tra cấu trúc header, version, payload length và tổng độ dài.
- `sx_bridge_make_device_id(...)` / `sx_bridge_envelope_matches_device(...)`: tạo và kiểm tra `device_id` ASCII zero-padded 16 byte; baseline `SX-001`.
- `sx_bridge_classify_uplink(...)`: chỉ nhận `ACK(0x02)`, `EVENT(0x03)`, `STATUS(0x05)` từ STM32 để publish về Edge.
- `sx_bridge_is_allowed_downlink(...)`: chỉ nhận `CMD(0x01)` và `POLICY_UPDATE(0x04)` từ MQTT để gửi xuống STM32.
- `sx_bridge_build_link_status_payload(...)`: tạo payload 7 byte, reserved luôn bằng 0.

Các hàm trên chỉ kiểm tra cấu trúc và hướng. ESP32 không có Device Key, không verify HMAC và không thay thế kiểm tra bảo mật trên STM32/Edge. ACK/EVENT/STATUS phải được Edge xác thực HMAC trước khi tin cậy; CMD/POLICY_UPDATE vẫn được STM32 xác thực HMAC/policy/replay như kiến trúc.

## Quy tắc tích hợp ở GĐ8B

1. ESP32 nhận byte UART, parser xác nhận frame/CRC trước khi xử lý payload.
2. Kiểm tra `device_id` của Envelope đúng thiết bị đang cấu hình trước khi publish/forward; baseline broker topic trong hợp đồng là `SX-001`.
2. Với `AUTH_ENVELOPE` từ STM32: chỉ chuyển nguyên payload Envelope lên MQTT topic tương ứng `ack`, `events`, `status` theo message type.
3. Với MQTT `cmd`: kiểm tra Envelope cấu trúc + hướng, đóng `AUTH_ENVELOPE` frame và gửi UART tới STM32.
4. Với MQTT `POLICY_UPDATE`: cùng cách chuyển tiếp; không tự áp dụng policy trên ESP32.
5. Gửi `LINK_STATUS` mỗi 500 ms và khi Wi-Fi/MQTT đổi trạng thái; offline được báo về STM32, không biến link status thành quyền điều khiển.
6. MQTT 3.1.1, QoS 1, retain=false cho command/ack/event/status; MQTT payload là raw Envelope bytes, không JSON/Base64.
7. TLS certificate validation phải bật cho MQTT over TLS; không dùng chế độ bỏ qua xác minh cert để demo.

## Thông tin cần chốt trước khi build firmware ESP-IDF

- Chính xác board/module ESP32-S3 và chân UART khả dụng.
- Phiên bản ESP-IDF mà nhóm cài đặt.
- UART TX/RX GPIO của ESP32, bảo đảm không xung đột flash/PSRAM/USB/JTAG và ngoại vi board.
- SSID/password chỉ cấu hình local, không commit.
- MQTT broker URI, port, tài khoản least-privilege và CA certificate/fingerprint.

Không đưa Wi-Fi credentials, broker password, private CA key hoặc Device Key vào Git.
