# SENTINEL-X – GĐ7B: Outbound ACK / EVENT / STATUS

Gói này triển khai lớp **serialize + HMAC-sign + allocate persistent outbound sequence** cho các EnvelopeV1 do STM32 phát về Edge. Gói không bật UART TX và không thay đổi output hardware.

## Các file mới

- `firmware/stm32/App/communication/Inc/sx_outbound.h`
- `firmware/stm32/App/communication/Src/sx_outbound.c`
- `firmware/stm32/tests/test_outbound_messages.c`

`App` và `App/communication/Inc` đã nằm trong source/include configuration của project trên branch `develop`, do đó không cần thêm source entry cho hai file này nếu project của bạn đúng branch đó.

## Các file hiện có được cập nhật bằng patch

- `sx_crypto_mbedtls.h/.c`: thêm HMAC-SHA256 signing API và callback.
- `sx_platform_port_at24c256.h/.c`: expose OUTBOUND sequence journal đã có trong persistence layer.

## Contract được tuân thủ

| Message | Type | Operation code | Payload |
"|---|---:|---|---:|"
| ACK | `0x02` | Echo command operation code | 34 bytes |
| EVENT | `0x03` | `0x2001`–`0x200A` | 24 bytes |
| STATUS | `0x05` | `0x0000` | 31 bytes |

Mỗi Envelope có header 49 bytes và tag HMAC-SHA256 32 bytes. Số sequence outbound được load từ journal OUTBOUND, tăng đơn điệu và commit **trước khi envelope được trả cho transport**. Gaps được phép; sequence không được tái sử dụng.

## Tích hợp

1. Giải nén các file mới vào thư mục gốc repository, giữ nguyên cấu trúc thư mục.
2. Kiểm tra working tree trước khi cập nhật các file đang tồn tại:

   ```powershell
   git status --short
   git branch --show-current
   ```

   Dùng branch `develop`. Nếu có thay đổi riêng chưa commit ở các file mà patch sửa, dừng và sao lưu/đối chiếu trước.

3. Kiểm tra patch trước:

   ```powershell
   git apply --check .\tools\gd7b_outbound_integration.patch
   ```

4. Nếu không có lỗi, áp dụng:

   ```powershell
   git apply .\tools\gd7b_outbound_integration.patch
   ```

5. Chạy host tests:

   ```powershell
   cd .\firmware\stm32\tests
   .\run_host_tests.ps1
   ```

   Test mới `test_outbound_messages.c` sử dụng signer giả chỉ để kiểm tra serializer, callback, sequence và byte layout. Nó **không phải** kiểm thử tính đúng đắn mật mã của HMAC.

6. Build STM32CubeIDE: Refresh, Clean Project, Build Project.

## API sử dụng về sau

- Sau khi `SX_Platform_AT24C256_Init()` thành công, gọi `SX_Platform_AT24C256_BindOutboundSequenceStore(&outbound_store)`.
- Dùng `sx_crypto_mbedtls_sign_callback` làm signer.
- Dùng Key Provider đã tích hợp từ GĐ7A.
- Truyền callback `generate_message_id` trả về UUID 128-bit hợp lệ, duy nhất trong phạm vi device/direction.
- Khởi tạo `sx_outbound_t` với OUTBOUND store; không truyền inbound replay guard store.
- Gọi `sx_outbound_build_ack/event/status()` trong foreground, không gọi trong ISR.

GĐ7B chưa nối module vào `SX_STM32_Process()` để phát ACK tự động. Đó là phần integration/TX của GĐ7C; package này chỉ tạo và kiểm tra đúng các Envelope outbound trước khi transport.

## Ràng buộc bảo mật và giới hạn

- Không dùng public test key `00..1F` làm device key.
- Không commit `SX-001.key` hoặc `sx_device_key_config.h`.
- `sx_outbound.c` giữ tag/key trong buffer tạm và zeroize key sau signing.
- UUID callback là dependency bắt buộc. Callback phải bảo đảm ID không lặp; ID không phải nguồn bảo mật và không thay thế sequence.
- AT24C256 journal được dùng theo baseline source hiện tại; contract v1.0 mô tả FRAM. Sai khác này phải được ghi nhận như prototype deviation/ADR trước deployment.
- Device Key vẫn đang được nhúng trong Flash ở prototype; không tuyên bố đây là key storage production.
