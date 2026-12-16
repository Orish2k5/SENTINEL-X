# SENTINEL-X – GĐ7C: UART TX và Runtime Outbound

## 1. Mục tiêu

Giai đoạn này hoàn thiện đường truyền dữ liệu chiều **STM32 → ESP32-S3** ở mức UART:

- Nhận kết quả xử lý Envelope từ App Core để xếp ACK.
- Chuyển Event Queue thành các EVENT Envelope đã ký HMAC.
- Tạo STATUS Envelope ban đầu và định kỳ (mặc định 5 giây).
- Đóng gói mỗi Envelope trong UART `AUTH_ENVELOPE` frame theo contract v1.0.
- Truyền bằng `HAL_UART_Transmit_IT`; ISR chỉ đánh dấu hoàn tất/lỗi. Việc xếp hàng, retry và xử lý message chạy ở foreground.

Giai đoạn này **không thay đổi logic output/actuator**, không cấu hình lại chân GPIO/TIM và không tạo lại Device Key.

## 2. Cấu trúc file

| File | Vai trò |
|---|---|
| `App/communication/Inc/sx_uart_tx_queue.h` | Queue TX có giới hạn 4 frame |
| `App/communication/Src/sx_uart_tx_queue.c` | FIFO copy frame; không ghi đè khi đầy |
| `App/communication/Inc/sx_message_id.h` | API tạo message ID |
| `App/communication/Src/sx_message_id.c` | UUIDv8 custom được dẫn xuất từ Device Key + device ID + outbound sequence |
| `Core/Inc/sx_uart_frame.h` | Bổ sung API encode UART frame |
| `Core/Src/sx_uart_frame.c` | Encode frame; giữ nguyên RX parser và CRC-16/CCITT-FALSE |
| `BSP/nucleo-f411re/Inc/sx_stm32_adapter.h` | API UART TX interrupt-driven và callback App Core |
| `BSP/nucleo-f411re/Src/sx_stm32_adapter.c` | `HAL_UART_Transmit_IT`, queue TX, callback hoàn tất/lỗi |
| `App/system/Inc/sx_runtime.h` | Runtime API và diagnostics |
| `App/system/Src/sx_runtime.c` | Lập lịch ACK → EVENT → STATUS, dùng outbound sequence journal |
| `Core/Src/main.c` | Bổ sung `HAL_UART_TxCpltCallback` |
| `tests/mock_hal/main.h` | Thêm prototype `HAL_UART_Transmit_IT` cho syntax-check |
| `tools/gd7c_small_changes.patch` | Diff tham khảo cho callback TX complete và HAL mock prototype |

`App` và `Core` đã được cấu hình là source entries trong project CubeIDE hiện tại, vì vậy package không chỉnh `.cproject`.

## 3. UART frame trên dây

Mỗi ACK/EVENT/STATUS là một EnvelopeV1 có HMAC-SHA256, được bọc thành UART frame `AUTH_ENVELOPE`:

```text
SOF[2] | frame_type[1] | payload_len[2, BE] | EnvelopeV1[N] | CRC16[2, BE]
```

- SOF: `A5 5A`.
- `frame_type`: `0x01` (`AUTH_ENVELOPE`).
- CRC: CRC-16/CCITT-FALSE, tính từ `frame_type` đến hết Envelope.
- Max UART frame: 216 byte.

Kích thước kỳ vọng theo contract:

| Loại | Envelope | UART frame |
|---|---:|---:|
| ACK | 115 byte | 122 byte |
| EVENT | 105 byte | 112 byte |
| STATUS | 112 byte | 119 byte |

ESP32-S3 phải forward nguyên Envelope bytes sau khi kiểm tra CRC của UART frame; không sửa hoặc serialize lại Envelope. ESP32 integration nằm ở giai đoạn tiếp theo.

## 4. Message ID và sequence

Runtime bind outbound sequence journal riêng trong AT24C256. `sx_outbound_init()` nạp high-water mark; mỗi Envelope mới dùng sequence kế tiếp và commit sequence **trước khi đưa frame vào UART queue**. Sequence gap được phép theo contract.

Message ID được tạo theo UUIDv8 custom: HMAC-SHA256 với Device Key trên domain separator, device ID, key ID và outbound sequence; 16 byte đầu được đặt version/variant bits tương ứng UUIDv8. Đây là ID dẫn xuất xác định, không phải UUID ngẫu nhiên. Sequence persistent là thành phần bảo đảm mỗi message mới có ID khác nhau qua reboot. Không dựa trên RNG chưa được xác minh trên target.

`key_id` hiện được Runtime cấu hình là `1`, phù hợp commissioning baseline của repository. Không thay đổi Device Key hoặc Key ID giữa chừng.

## 5. Lập lịch TX

Runtime chỉ cho một Envelope ở trạng thái đang truyền tại một thời điểm:

1. ACK được ưu tiên cao nhất.
2. EVENT tiếp theo; Event được giữ ở pending slot đến khi HAL báo TX complete.
3. STATUS được tạo ngay sau khi Runtime sẵn sàng và sau đó mặc định mỗi 5000 ms.

Nếu TX lỗi, Runtime dựng lại Envelope với outbound sequence/message ID mới (sequence gap là hợp lệ) và retry tối đa 3 lần. Mỗi lần truyền phải có callback hoàn tất trong 500 ms (mặc định `SX_RUNTIME_TX_TIMEOUT_MS`); thiếu callback sẽ latch outbound fault. Sau 3 lần lỗi hoặc TX timeout, Runtime gọi đường `sx_app_force_off()` hiện có. Không có auto-resend như một command mới ở phía Edge.

ACK pending queue có 8 slot. Nếu vượt capacity, ACK mới nhất bị drop và `SX_Runtime_DroppedAckCount()` tăng. RAM Event Queue vẫn là queue giới hạn từ GĐ7B.2, chưa persistent qua reset/mất nguồn.

**Giới hạn xác nhận:** `HAL_UART_TxCpltCallback` chỉ xác nhận STM32 đã hoàn tất phát byte qua UART; nó không chứng minh ESP32 hoặc Edge đã nhận/kiểm tra HMAC. ACK ở cấp ESP32/Edge và cơ chế retry end-to-end sẽ thuộc các giai đoạn sau.

Status bit `UART_LINK_UP` ở bản này biểu thị USART1 TX service đã được khởi tạo trên MCU, không phải xác nhận vật lý rằng ESP32 đang nhận dữ liệu. `EDGE_WIFI_UP` chỉ được đặt khi có Link Status heartbeat còn mới trong giới hạn `SX_LINK_TIMEOUT_MS`.

## 6. Điều kiện trước khi Runtime chạy trên board

- USART1 đã được cấu hình TX/RX, 115200 baud, 8N1; NVIC/USART1 IRQ đang hoạt động như luồng RX hiện tại.
- EEPROM AT24C256 đã được commissioning hợp lệ cho cả inbound và outbound sequence journals. Firmware vẫn fail-closed nếu journal trống/hỏng; **không tự provision EEPROM lúc boot**.
- Device Key local đã tồn tại với `key_id=1`; package không chứa và không sửa file key.
- Không bật RDP hoặc thay đổi bảo vệ Flash trong giai đoạn này.

## 7. Cách cài an toàn trên Windows

1. Commit hoặc sao lưu các thay đổi hiện tại. Đảm bảo repository ở branch `develop`.
2. Giải nén ZIP vào một thư mục tạm **bên ngoài repository**, ví dụ `E:\Temp\SENTINELX_GD7C_UART_TX_Package`. ZIP chỉ chứa staging source; giải nén không ghi đè project.
3. Mở PowerShell tại thư mục gốc `Sentinel-X`, chạy (đổi đường dẫn staging nếu bạn giải nén ở vị trí khác):

   ```powershell
   & "E:\Temp\SENTINELX_GD7C_UART_TX_Package\apply_gd7c_uart_tx.ps1" -RepoRoot .
   ```

   Script kiểm tra branch và Git blob hashes của các file nền trước khi cài. Nếu source khác bản baseline, script dừng; không force và không bỏ qua kiểm tra. Các file được thay thế sẽ được backup trong `%TEMP%\SENTINELX_GD7C_backup_*`.
4. Chạy host tests:

   ```powershell
   cd .\firmware\stm32\tests
   .\run_host_tests.ps1
   ```

   Ba test mới cần xuất hiện:

   - `test_uart_frame_encode.c` – 11 checks.
   - `test_uart_tx_queue.c` – 15 checks.
   - `test_message_id.c` – 12 checks.

   Các test GĐ7A, GĐ7B và GĐ7B.2 cũng phải tiếp tục PASS.
5. Trong STM32CubeIDE: Refresh Project → Clean Project → Build Project.

Không chạy lại `generate_device_key.py`. Nếu installer báo source mismatch, gửi thông báo lỗi và `git status --short`; không dùng patch force.

## 8. Các kiểm tra đã thực hiện khi đóng gói

- UART frame encoder + parser round-trip: 11/11 PASS.
- UART TX FIFO queue: 15/15 PASS.
- UUIDv8 deterministic ID logic: 12/12 PASS. Bài test này dùng signer giả để kiểm tra logic ID/sequence; nó **không** thay thế kiểm tra HMAC Mbed TLS thực tế đã có ở giai đoạn trước.
- Adapter và Runtime được GCC kiểm tra cú pháp với declaration-only HAL/module stubs, `-std=c11 -Wall -Wextra -Werror -pedantic`: PASS.

Chưa chạy full host suite trong repository local của bạn, chưa build bằng STM32CubeIDE và chưa đo byte TX trên board vật lý. Những bước đó cần thực hiện sau khi tích hợp package.

## 9. Sau GĐ7C

Sau khi host tests và CubeIDE build PASS, bước tiếp theo sẽ là kiểm tra UART TX trên board bằng ESP32-S3 hoặc logic analyzer, rồi xây ESP32-S3 UART bridge nhận `AUTH_ENVELOPE`, xác minh framing/CRC và forward nguyên Envelope qua MQTT. GĐ7C chưa hoàn tất kiểm thử end-to-end.
