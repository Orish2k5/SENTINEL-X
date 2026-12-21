# SENTINEL-X — GĐ8B: ESP32-S3 UART Driver cho N16R8

## 1. Mục tiêu và phạm vi

GĐ8B nối lõi portable GĐ8A với UART phần cứng của ESP32-S3 bằng ESP-IDF. Thành phần này cung cấp:

- UART1, 115200 baud, 8 data bits, no parity, 1 stop bit (8N1), không hardware flow control.
- RX event task: đọc byte, feed parser GĐ8A, chỉ chuyển frame đã qua CRC.
- Kiểm tra EnvelopeV1 cấu trúc, Device ID `SX-001` (có thể cấu hình) và hướng bản tin.
- Callback uplink ACK/EVENT/STATUS cho tầng MQTT GĐ8C.
- API downlink chỉ nhận CMD/POLICY_UPDATE đúng Device ID, đóng `AUTH_ENVELOPE` UART frame và đưa vào TX queue.
- TX worker task dùng UART driver ring buffer; không block tác vụ MQTT gọi API ngoài thời gian enqueue.
- LINK_STATUS task: gửi ngay khi trạng thái Wi-Fi/MQTT đổi và heartbeat mỗi 500 ms.
- Bộ đếm RX/TX/overflow/drop để phục vụ chẩn đoán.

Không có Wi-Fi/MQTT/TLS trong GĐ8B. Không có Device Key, không verify HMAC và không ký lại Envelope. ESP32 chỉ kiểm tra cấu trúc/CRC/hướng và forward đúng byte; STM32/Edge vẫn chịu trách nhiệm xác thực HMAC tại đúng điểm của kiến trúc.

## 2. Board và GPIO mặc định

Target: **ESP32-S3-DevKitC-1-N16R8 / ESP32-S3-WROOM-1-N16R8**.

| Tín hiệu | ESP32-S3 | STM32F411RE NUCLEO | Ghi chú |
|---|---|---|---|
| ESP32 TX → STM32 RX | GPIO17 / U1TXD | PB7 / USART1_RX | UART1 full-duplex |
| ESP32 RX ← STM32 TX | GPIO18 / U1RXD | PB6 / USART1_TX | UART1 full-duplex |
| GND | GND | GND | Bắt buộc nối chung |

GPIO17/18 là chân U1TXD/U1RXD và được đưa ra header trên ESP32-S3-DevKitC-1-N16R8. GPIO43/44 tiếp tục dành cho UART0/USB-to-UART console, không dùng cho bridge. GPIO35–37 được dành cho giao tiếp flash/PSRAM trên biến thể octal; code kiểm tra cấu hình cũng loại GPIO26–37, GPIO0/3/45/46, GPIO19/20 và GPIO43/44 khỏi danh sách bridge GPIO mặc định.

**Quan trọng:** tên module N16R8 không tự xác nhận pinout của carrier board bên thứ ba. Nếu board của nhóm không phải DevKitC-1 hoặc GPIO17/18 đang nối ngoại vi khác, hãy kiểm tra sơ đồ board trước khi đấu dây và đổi GPIO trong `menuconfig`. Không đấu nguồn 5 V vào GPIO. Chỉ nối TX↔RX chéo và GND chung; không nối 3V3 giữa hai board nếu cả hai đã có nguồn riêng.

## 3. ESP-IDF version

Dùng **ESP-IDF v5.5.7** (stable patch release) cho baseline này. Không dùng v6.2-beta. Các API driver được sử dụng là UART driver/FreeRTOS của ESP-IDF: `uart_driver_install`, `uart_param_config`, `uart_set_pin`, `uart_read_bytes`, `uart_write_bytes`, `uart_wait_tx_done`.

Cài Espressif ESP-IDF v5.5.7 bằng ESP-IDF Installation Manager hoặc ESP-IDF VS Code extension và mở terminal đã export môi trường IDF. Xác nhận:

```powershell
idf.py --version
```

Kết quả cần thể hiện `ESP-IDF v5.5.7`.

## 4. Tích hợp vào repo

Giải nén ZIP bên ngoài repo, sau đó chạy PowerShell tại bất kỳ thư mục nào:

```powershell
& "E:\Temp\SENTINELX_GD8B_ESP32_UART_Driver_Package\tools\apply_gd8b.ps1" -RepoRoot "E:\SENTINEL-X"
```

Thay hai đường dẫn theo máy của bạn. Script yêu cầu GĐ8A đã được tích hợp. Các file bị cập nhật sẽ được backup thành `*.gd8b.bak`; không xóa module khác.

## 5. Host tests

Có GCC trong PATH:

```powershell
cd .\firmware\esp32\tests
.\run_host_tests.ps1
```

Hoặc:

```bash
cd firmware/esp32/tests
./run_host_tests.sh
```

Host tests kiểm tra lại GĐ8A (56 checks) và bổ sung kiểm tra GPIO khả dụng cho N16R8 (27 checks). Các test này không thay thế ESP-IDF target build hoặc kiểm thử dây UART.

## 6. ESP-IDF build

Từ terminal ESP-IDF, vào thư mục project:

```powershell
cd .\firmware\esp32
idf.py set-target esp32s3
idf.py menuconfig
idf.py build
```

Trong menu `SENTINEL-X UART bridge`, kiểm tra:
- Device ID: `SX-001`
- UART1 TX GPIO: `17`
- UART1 RX GPIO: `18`

Nếu board carrier khác pinout, thay GPIO theo schematic. `sx_n16r8_uart_pair_is_available()` chặn các chân bị coi là reserved/unsafe đối với biến thể N16R8.

GĐ8B tạo một app skeleton: `app_main.c` khởi động UART driver và log uplink nhận được. Wi-Fi/MQTT vẫn offline; `LINK_STATUS` sẽ báo hai trường này là 0. GĐ8C sẽ thay callback log bằng publish queue MQTT và cập nhật trạng thái mạng.

## 7. Kiểm thử phần cứng sau khi build

Chưa tự động thực hiện trong package này. Sau khi nạp firmware ESP32 và firmware STM32 đã build thành công:

1. Tắt nguồn hai board trước khi đấu dây.
2. ESP32 GPIO17 → STM32 PB7 (USART1_RX).
3. ESP32 GPIO18 ← STM32 PB6 (USART1_TX).
4. GND ESP32 ↔ GND STM32.
5. Cấp nguồn riêng qua USB cho từng board; không cấp 5 V vào GPIO.
6. Mở ESP32 monitor và STM32 debug/monitor. Xác nhận LINK_STATUS heartbeat xuất hiện ở STM32; gửi command test hợp lệ từ Edge giả lập/harness sau khi có GĐ8C.
7. Dùng logic analyzer/USB-UART phù hợp nếu cần xác nhận byte-level frame và CRC.

Không đánh dấu UART hardware integration PASS chỉ vì `idf.py build` thành công. Cần bằng chứng hai board thực sự trao đổi dữ liệu.

## 8. API tích hợp GĐ8C

- `sx_uart_driver_init(config, callback, context)`
- `sx_uart_driver_start()`
- `sx_uart_driver_send_downlink(envelope, length)` — chỉ CMD/POLICY_UPDATE cùng Device ID.
- `sx_uart_driver_set_network_state(wifi_online, mqtt_online)` — trigger LINK_STATUS khi state đổi; heartbeat vẫn phát mỗi 500 ms.
- `sx_uart_driver_get_stats(&stats)`

Callback uplink chạy trong RX task. Nó phải copy dữ liệu vào queue MQTT và return nhanh; không nên gọi hàm publish có thể block trực tiếp trong callback.

## 9. Cấu trúc được thêm

```text
firmware/esp32/
  CMakeLists.txt
  sdkconfig.defaults
  main/
    CMakeLists.txt
    app_main.c
  components/uart_bridge/
    Kconfig.projbuild
    CMakeLists.txt
    include/
      sx_uart_board_config.h
      sx_uart_driver.h
      sx_bridge_core.h        # từ GĐ8A
      sx_uart_frame.h         # từ GĐ8A
    src/
      sx_uart_board_config.c
      sx_uart_driver_espidf.c
      sx_bridge_core.c        # từ GĐ8A
      sx_uart_frame.c         # từ GĐ8A
```

## 10. Trạng thái xác minh

- GĐ8A portable host tests: được giữ nguyên từ package GĐ8A.
- GĐ8B GPIO policy tests: được chạy trên host với GCC.
- ESP-IDF compile/flash và giao tiếp hai board: phải chạy trên máy có ESP-IDF và phần cứng thật; không thể khẳng định từ host test trong package.
