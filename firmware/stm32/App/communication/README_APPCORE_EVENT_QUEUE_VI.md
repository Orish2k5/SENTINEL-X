# SENTINEL-X — GĐ7B.2: App Core Integration + Event Queue

Gói này nối phần Outbound Message đã hoàn thành ở GĐ7B với App Core, đồng thời bổ sung một Event Queue có giới hạn để chuẩn bị cho GĐ7C (UART TX).

## 1. Nội dung gói

- `firmware/stm32/App/communication/Inc/sx_event_queue.h`
- `firmware/stm32/App/communication/Src/sx_event_queue.c`
- `firmware/stm32/tests/test_event_queue.c`
- `firmware/stm32/tests/test_app_core_events.c`
- `firmware/stm32/tests/test_outbound_app_bridge.c`
- `tools/gd7b_appcore_event_queue.patch`
- `tools/apply_gd7b_appcore_event_queue.ps1`

Patch tích hợp sửa các file hiện có:

- `App/system/Inc/sx_app_core.h`
- `App/system/Src/sx_app_core.c`
- `App/communication/Inc/sx_outbound.h`
- `App/communication/Src/sx_outbound.c`
- `App/system/Inc/sx_runtime.h`
- `App/system/Src/sx_runtime.c`

Gói này giả định bạn đã tích hợp và kiểm tra thành công package GĐ7B trước đó, trong đó `sx_outbound.h/.c`, HMAC signing và outbound sequence binding đã tồn tại.

## 2. Chức năng được bổ sung

### App Core → ACK

` sx_app_process_envelope()` giữ lại correlation data của request: `message_id`, `sequence`, `operation_code`. `sx_app_result_t` bổ sung các trường để tầng Outbound có thể tạo ACK.

`ack_required` chỉ được bật sau khi:

1. Envelope parse hợp lệ.
2. HMAC được xác thực.
3. Payload schema được kiểm tra hợp lệ.
4. Inbound sequence được commit thành công.

Do đó, frame sai HMAC hoặc sequence replay không được chuyển thành ACK. Request đã xác thực và đã tiêu thụ sequence có thể nhận ACK cho kết quả xử lý, kể cả khi bị policy từ chối hoặc rate-limit.

### App Core → EVENT

Các kết quả quan trọng được chuyển thành event theo registry trong Interface Contract v1.0:

- `AUTH_FAILURE`, `REPLAY_REJECT`, `POLICY_DENY`, `RATE_LIMIT`
- `LINK_LOST`, `STORAGE_FAIL`, `POLICY_APPLIED`
- `PARAM_REJECT`, `SAFE_MODE_ENTERED`

Event không xác thực (ví dụ HMAC sai) không dùng message ID do phía gửi cung cấp làm correlation ID. Event liên quan đến request chỉ mang correlation ID sau khi HMAC đã hợp lệ.

### Event Queue

- FIFO, capacity 8 event.
- `peek()` không xóa event; tầng truyền thông chỉ gọi `pop()` sau khi gửi thành công.
- Khi đầy, event severity cao hơn có thể đẩy event severity thấp hơn ra khỏi queue. Event cùng severity không thay thế nhau.
- Mỗi event bị drop hoặc bị evict làm tăng `dropped_event_count` (counter saturating, không wrap về 0).
- Queue overflow không làm thay đổi kết quả xác thực, replay guard, policy hoặc quyết định output của App Core.
- Queue được xử lý ở foreground, không gọi từ ISR.

**Giới hạn quan trọng:** queue trong bước này là RAM-only; event chưa được giữ qua reset/power loss. Đây chưa phải Persistent Event Queue hoàn chỉnh và không được xem là audit log bền vững. Cơ chế lưu event bền vững/replay-dedup cần được thiết kế và kiểm tra ở bước riêng trước khi công bố khả năng lưu audit chống mất điện.

### App Core → STATUS

` sx_outbound_status_from_app_core()` chuyển snapshot App Core thành STATUS payload model theo contract, gồm policy version, inbound high-water, uptime, trạng thái output, counters và các flags SAFE_MODE/UART/Edge/Event Queue.

Runtime expose:

- `SX_Runtime_EventPeek()`
- `SX_Runtime_EventPop()`
- `SX_Runtime_EventCount()`
- `SX_Runtime_DroppedEventCount()`

Chưa có UART TX trong gói này; chưa có lịch phát STATUS định kỳ. Các hàm `EventPeek/Pop` chỉ là API cho bước truyền thông kế tiếp.

## 3. Cách cài đặt trên Windows

1. Đảm bảo đang ở branch `develop` và sao lưu các thay đổi chưa commit.
2. Giải nén ZIP vào thư mục gốc repository `SENTINEL-X`, chọn merge folder nếu Windows hỏi.
3. Mở PowerShell ở thư mục gốc và chạy:

   ```powershell
   .\tools\apply_gd7b_appcore_event_queue.ps1
   ```

   Script kiểm tra branch `develop`, chạy `git apply --check` và chỉ sau đó mới áp dụng patch. Nếu kiểm tra không thành công, script dừng; không dùng `--reject`, force hoặc sửa patch bằng tay để bỏ qua xung đột.

4. Chạy toàn bộ host tests:

   ```powershell
   cd .\firmware\stm32\tests
   .\run_host_tests.ps1
   ```

   Runner hiện tại tự phát hiện `.c` trong `App/*/Src` và các `test_*.c` ở thư mục tests. Kết quả cần có các test mới:
   - `test_event_queue.c`
   - `test_app_core_events.c`
   - `test_outbound_app_bridge.c`

5. Mở STM32CubeIDE → Refresh Project → Clean Project → Build Project.

6. Trước khi commit, kiểm tra `git status --short`. Không đưa Device Key hoặc file `sx_device_key_config.h` vào Git.

## 4. Kết quả kiểm thử độc lập của gói

- Event Queue: 31 checks.
- Outbound ↔ App Core mapping (ACK / EVENT / STATUS): 21 checks.
- App Core integration test được thêm vào repository host suite; cần chạy trên source đầy đủ sau khi áp dụng patch.
- Integration patch đã qua `git apply --check` trên fixture kiểm tra patch được dựng theo context của các file đích.

Các kiểm tra độc lập trên không thay thế việc chạy toàn bộ host test suite và STM32CubeIDE build trên repository thực tế của bạn.

## 5. Phạm vi chưa làm

- Chưa thêm UART TX hoặc thay đổi UART RX/ISR.
- Chưa bật truyền ACK/EVENT/STATUS lên ESP32-S3.
- Chưa có periodic STATUS scheduler.
- Event Queue hiện chưa persistent qua reboot.
- Không thay đổi output driver, pin mapping hoặc kiến trúc hardware output đang chờ nhóm thống nhất.
