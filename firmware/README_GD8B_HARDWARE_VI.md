# SENTINEL-X — GĐ8B-HW: Hardware Bring-up STM32F411RE ↔ ESP32-S3-N16R8

## 1. Mục tiêu và phạm vi

Giai đoạn này xác nhận kết nối UART vật lý giữa NUCLEO-F411RE (STM32F411RE) và board ESP32-S3-N16R8 đã tích hợp firmware GĐ8B.

Phạm vi:
- Kết nối UART1 ESP32 ↔ USART1 STM32 ở 115200, 8N1.
- Xác nhận LINK_STATUS từ ESP32 đến STM32.
- Xác nhận Envelope STATUS từ STM32 đến ESP32 và log callback uplink.
- Kiểm tra hành vi khi mất heartbeat.

Không thuộc phạm vi:
- Wi-Fi/MQTT/TLS (GĐ8C).
- Gửi command CMD/POLICY_UPDATE end-to-end từ Edge (GĐ8C/8D).
- Kết nối LED, buzzer hoặc actuator (kiến trúc output vẫn để riêng).
- Kiểm thử bảo mật HMAC trên ESP32. ESP32 không giữ Device Key và không xác thực HMAC.

## 2. Cấu hình giao tiếp đã xác định

### STM32 — NUCLEO-F411RE

Theo `firmware/stm32/Sentinel-X.ioc`:
- USART1_TX = PB6.
- USART1_RX = PB7.
- 115200 baud, 8 data bits, no parity, 1 stop bit, no flow control.

Vị trí trên ST Morpho header theo ST UM1724 Rev 17, Table 29:
- PB6: CN10 pin 17.
- PB7: CN7 pin 21.
- GND: ví dụ CN7 pin 19 (CN7 pin 20 cũng là GND).

### ESP32-S3

Cấu hình mặc định trong package GĐ8B:
- UART1.
- TX = GPIO17 (U1TXD).
- RX = GPIO18 (U1RXD).
- 115200, 8N1.

Lưu ý: GPIO17/18 là cấu hình cho ESP32-S3-DevKitC-1 N16R8. Tên module N16R8 không xác định duy nhất pinout của carrier board. Phải đối chiếu nhãn GPIO/schematic của board thực tế trước khi cắm dây. Nếu board dùng GPIO17/18 cho ngoại vi khác, đổi menuconfig và xác minh lại.

## 3. Sơ đồ đấu dây

| Từ | Đến | Ý nghĩa |
|---|---|---|
| STM32 PB6 / USART1_TX (CN10 pin 17) | ESP32 GPIO18 / UART1_RX | STM32 → ESP32 |
| STM32 PB7 / USART1_RX (CN7 pin 21) | ESP32 GPIO17 / UART1_TX | ESP32 → STM32 |
| STM32 GND (ví dụ CN7 pin 19) | ESP32 GND | Mass tham chiếu chung |

**Không nối PB6 với GPIO17 hoặc PB7 với GPIO18**: UART phải đấu TX→RX chéo.

## 4. Quy tắc cấp nguồn và an toàn

1. Tắt/ngắt USB của cả hai board trước khi đấu dây.
2. Chỉ đấu ba dây UART TX, UART RX, GND như bảng trên.
3. Cấp nguồn riêng cho từng board qua USB trong lần bring-up đầu tiên.
4. Không nối 5V vào bất kỳ GPIO nào.
5. Không cần nối 3V3 giữa hai board khi mỗi board đã có nguồn riêng.
6. Không gắn actuator/output ngoại vi trong bài thử đầu tiên. Giữ hệ thống ở safe/off state.
7. Nếu board ESP32 không phải DevKitC-1, dùng nhãn GPIO trên PCB và schematic của đúng carrier board; không suy ra vị trí chân chỉ từ tên N16R8.

## 5. Điều kiện phần mềm trước khi đấu

### ESP32

- ESP-IDF terminal nhận `ESP-IDF v5.5.7`.
- Project GĐ8B build thành công.
- `menuconfig`: Device ID `SX-001`, UART1 TX GPIO17, RX GPIO18 (hoặc GPIO đã được xác minh cho carrier board).
- Flash firmware thành công.
- Mở serial monitor trên cổng USB console của ESP32.

Log khởi động mong đợi từ app GĐ8B:

```text
UART1 ready: baud=115200 TX=GPIO17 RX=GPIO18 device=SX-001
SENTINEL-X ESP32-S3 UART bridge started (Wi-Fi/MQTT pending GĐ8C)
```

Tên COM và cổng USB console tùy board/driver; không giả định COM cố định.

### STM32

- Build firmware STM32 thành công.
- Đã sửa lỗi định nghĩa trùng `HAL_UART_TxCpltCallback` (chỉ một định nghĩa trong project); callback đó gọi `SX_STM32_UartTxCompleteCallback(huart)`.
- `HAL_UART_RxCpltCallback` gọi `SX_STM32_UartRxCompleteCallback(huart)`.
- `HAL_UART_ErrorCallback` gọi `SX_STM32_UartErrorCallback(huart)`.
- USART1 được khởi tạo 115200, 8N1, TX/RX.
- `SX_Runtime_Init()` thành công và runtime chạy `SX_STM32_Process()` trong foreground loop.
- Không có output/actuator được nối trong bài thử này.

## 6. Trình tự bring-up

### H0 — Kiểm tra tĩnh, chưa cấp nguồn

- [ ] Xác nhận đúng board NUCLEO-F411RE.
- [ ] Xác nhận đúng board ESP32-S3-N16R8 và tìm nhãn GPIO17/GPIO18.
- [ ] Đối chiếu lại TX/RX theo bảng dây.
- [ ] Kiểm tra dây không chạm chân nguồn 5V/3V3.
- [ ] Xác nhận không cắm output/actuator.

### H1 — Khởi động độc lập từng board

1. Chưa nối UART giữa hai board.
2. Nạp firmware ESP32 và mở monitor. Xác nhận log khởi động UART1 như mục 5.
3. Nạp firmware STM32 bằng STM32CubeIDE. Xác nhận chương trình không rơi vào Error_Handler hoặc safe loop do lỗi khởi tạo.
4. Tắt nguồn hai board trước khi nối dây.

### H2 — Kết nối UART vật lý

1. Nối PB6 → GPIO18.
2. Nối PB7 → GPIO17.
3. Nối GND ↔ GND.
4. Cắm USB cấp nguồn riêng cho từng board.
5. Mở ESP32 monitor và STM32 Debug/Live Expressions nếu cần.

### H3 — Xác nhận ESP32 → STM32 (LINK_STATUS)

- ESP32 GĐ8B gửi frame LINK_STATUS ban đầu ngay khi start và heartbeat định kỳ 500 ms.
- LINK_STATUS gồm 7 byte: `wifi_state`, `mqtt_state`, `reserved=0`, `esp32_uptime_ms` uint32 big-endian.
- UART frame có SOF `A5 5A`, frame type `02`, length `00 07`, payload 7 byte và CRC16-CCITT-FALSE.
- Khi GĐ8B chưa triển khai Wi-Fi/MQTT, `wifi_state=0`, `mqtt_state=0` là đúng.
- Xác nhận trên STM32 bằng debugger/biến trạng thái link của runtime hoặc trace phù hợp. Không dùng log từ ESP32 làm bằng chứng rằng STM32 đã nhận frame.

Nếu có logic analyzer, đo GPIO17 (ESP32 TX) so với GND. Phải thấy burst UART 115200 8N1, frame bắt đầu `A5 5A 02 00 07` lặp khoảng 500 ms.

### H4 — Xác nhận STM32 → ESP32 (STATUS Envelope)

- GĐ7C runtime dự kiến phát STATUS ban đầu và định kỳ khoảng 5 giây khi scheduler hoạt động.
- ESP32 RX task dùng parser GĐ8A, kiểm tra frame CRC, EnvelopeV1 structure, Device ID và hướng ACK/EVENT/STATUS.
- `app_main.c` hiện log callback uplink theo dạng:

```text
STM32 uplink accepted: type=STATUS bytes=<length>
```

- Khi thấy log hợp lệ, đây là bằng chứng frame đã đi từ STM32 sang ESP32 và vượt qua parser/bridge validation phía ESP32.
- Nếu không thấy log, kiểm tra dây PB6→GPIO18, GND, baud rate, STM32 UART TX callback, runtime STATUS scheduler và ESP32 RX task.

### H5 — Kiểm tra mất heartbeat (chỉ khi hệ thống đang safe/off)

1. Chỉ thực hiện khi chưa nối actuator/output công suất; xác nhận hệ thống đang safe/off.
2. Tắt nguồn cả hai board. Tháo cả hai dây tín hiệu TX/RX, giữ dây GND nếu cần. Không để TX từ board đang bật đi vào GPIO của board đã tắt nguồn.
3. Cấp nguồn cho STM32 một mình, giữ ESP32 không cấp nguồn và hai đường tín hiệu vẫn tháo rời.
4. Chờ quá 3000 ms; xác nhận STM32 chuyển sang trạng thái link offline/safe theo implementation hiện tại.
5. Tắt nguồn STM32, nối lại TX/RX đúng sơ đồ, cấp nguồn lại cho cả hai board. Xác nhận heartbeat quay lại và link được phục hồi theo runtime.

Không thực hiện bài test này khi actuator có thể tạo chuyển động hoặc output công suất đang kết nối.

## 7. Tiêu chí PASS/FAIL

| ID | Hạng mục | PASS khi |
|---|---|---|
| H0 | Wiring inspection | Đúng TX→RX, RX←TX, GND chung, không có nối 5V vào GPIO |
| H1 | Independent boot | Hai board nạp/chạy firmware không lỗi khởi tạo |
| H2 | ESP32 UART init | Log báo UART1 115200, đúng GPIO và SX-001 |
| H3 | ESP32→STM32 | STM32 nhận LINK_STATUS heartbeat; logic analyzer/debugger xác nhận |
| H4 | STM32→ESP32 | ESP32 log `STM32 uplink accepted: type=STATUS` |
| H5 | Link-loss | Mất heartbeat >3 giây làm STM32 vào trạng thái offline/safe; kết nối lại phục hồi đúng |

Không đánh dấu GĐ8B Hardware PASS nếu chỉ build firmware thành công hoặc chỉ thấy log UART ready. Cần bằng chứng frame thực tế hai chiều.

## 8. Những gì chưa được kiểm chứng ở GĐ8B-HW

- Chưa có Wi-Fi/MQTT/TLS; thuộc GĐ8C.
- Chưa thử gửi CMD/POLICY_UPDATE hợp lệ từ Edge qua MQTT xuống STM32; cần GĐ8C/8D.
- Chưa xác thực HMAC tại ESP32 và không được bổ sung Device Key vào ESP32.
- Chưa kiểm thử vật lý trên board trong tài liệu này. Người vận hành cần ghi log/ảnh/logic-analyzer capture vào checklist.

## 9. Phiếu ghi nhận kết quả

| Trường | Kết quả |
|---|---|
| ESP32 board exact model/revision | |
| STM32 board revision | |
| ESP-IDF version | |
| ESP32 COM port | |
| STM32 build result | |
| ESP32 build/flash result | |
| H0 wiring inspection | PASS / FAIL |
| H1 independent boot | PASS / FAIL |
| H2 ESP32 UART init | PASS / FAIL |
| H3 ESP32→STM32 LINK_STATUS | PASS / FAIL |
| H4 STM32→ESP32 STATUS | PASS / FAIL |
| H5 link-loss / recovery | PASS / FAIL |
| Evidence file names | |
| Notes / defects | |

## 10. Tài liệu tham chiếu

- ST UM1724 Rev 17, Table 29, page 59: ST Morpho pin mapping for NUCLEO-F411RE (PB6 at CN10 pin 17, PB7 at CN7 pin 21, GND locations).
  https://www.st.com/resource/en/user_manual/dm00105823.pdf
- Espressif ESP32-S3-DevKitC-1 v1.1 User Guide: GPIO17/U1TXD and GPIO18/U1RXD header mapping.
  https://docs.espressif.com/projects/esp-dev-kits/en/latest/esp32s3/esp32-s3-devkitc-1/user_guide_v1.1.html
- ESP-IDF UART API: pin routing through `uart_set_pin()`.
  https://docs.espressif.com/projects/esp-idf/en/latest/esp32s3/api-reference/peripherals/uart.html
