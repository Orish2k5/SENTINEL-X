# SENTINEL-X – Key Provider / Device Key Provisioning package

Gói này bổ sung prototype Key Provider cho STM32F411RE, công cụ tạo Device Key cục bộ và host test.

> **Cảnh báo bảo mật:** phiên bản này nhúng Device Key vào firmware Flash qua một header local bị `.gitignore`. Đây chỉ là phương án prototype để hoàn thiện luồng HMAC; không tương đương secure element và không được xem là bảo vệ khóa cấp production. Không đưa key thật vào Git, log, ảnh chụp màn hình, báo cáo hoặc chat.

## Thành phần trong ZIP

- `firmware/stm32/App/security/Inc/sx_key_provider_compiled.h` – API bind Key Provider.
- `firmware/stm32/App/security/Src/sx_key_provider_compiled.c` – implementation lấy key theo `key_id`.
- `firmware/stm32/tests/key_provisioning_test/sx_device_key_config.h` – public test key fixture, chỉ dành cho host test.
- `firmware/stm32/tests/test_key_provider.c` – unit tests cho Key Provider.
- `tools/provisioning/generate_device_key.py` – sinh Device Key ngẫu nhiên và hai file provisioning local.
- `tools/provisioning/key_provider_integration.patch` – thay đổi cần áp dụng vào các file đã tồn tại.
- `tools/provisioning/apply_integration_patch.ps1` – kiểm tra rồi áp dụng patch trên Windows.

ZIP **không chứa Device Key thật** và không chứa `sx_device_key_config.h` đã sinh.

## Cách cài vào repository

1. Giải nén ZIP trực tiếp vào thư mục gốc `SENTINEL-X` (thư mục có `.git`, `.gitignore`, `firmware`, `protocol`). Chọn merge folder nếu Windows hỏi.
2. Mở PowerShell tại thư mục gốc repository và chạy:

   ```powershell
   .\tools\provisioning\apply_integration_patch.ps1
   ```

   Script sẽ chạy `git apply --check` trước. Nếu patch không khớp source local, script dừng và không ép áp dụng. Không dùng `--reject` hoặc force để bỏ qua xung đột.

3. Sinh key local cho thiết bị `SX-001`:

   ```powershell
   python .\tools\provisioning\generate_device_key.py --device-id SX-001 --key-id 1
   ```

   Script tạo:
   - `secrets/device_keys/SX-001.key` – 64 ký tự hex + newline.
   - `firmware/stm32/App/security/Inc/sx_device_key_config.h` – header chứa đúng cùng key để build firmware.

   Nếu một trong hai file đã tồn tại, script từ chối ghi đè. Không xóa hoặc chạy lại để tạo key mới nếu chưa có quy trình rotation/reprovisioning.

4. Trên Windows, giới hạn ACL của Edge secret. Ví dụ cho tài khoản Windows hiện tại:

   ```powershell
   icacls ".\secrets\device_keys\SX-001.key" /inheritance:r
   icacls ".\secrets\device_keys\SX-001.key" /grant:r "$($env:USERNAME):(R)"
   ```

   Khi chạy Edge Backend bằng service account riêng, cấp quyền đọc cho đúng service account đó.

5. Chạy host tests:

   ```powershell
   cd .\firmware\stm32\tests
   .\run_host_tests.ps1
   ```

   Test fixture public được đặt trước include paths của App để test không đọc header chứa key thật.

6. Mở STM32CubeIDE, refresh project, Clean Project rồi Build Project. `App` đã là source entry và `App/security/Inc` đã là include path trong `.cproject` của nhánh được đối chiếu. Nếu project local của bạn khác, kiểm tra source/include path trước khi build.

## Điều kiện kiểm tra

- `test_key_provider.c`: callback đã bind; key ID 1 lấy được đúng 32 byte test fixture; key ID lạ bị từ chối và output buffer được zero; NULL output bị từ chối.
- Các host tests cũ vẫn PASS.
- STM32CubeIDE Clean + Build PASS khi header local đã được sinh.

Host test dùng key công khai của protocol, **không xác minh việc bảo vệ Device Key thật**.

## Lưu ý quan trọng về vận hành

- Không commit `secrets/device_keys/SX-001.key`.
- Không commit `firmware/stm32/App/security/Inc/sx_device_key_config.h`.
- Kiểm tra `git status --ignored` và `git check-ignore -v` trước khi commit.
- Header được nhúng trong firmware; người có khả năng đọc firmware/Flash có thể có cơ hội trích xuất key tùy theo cấu hình bảo vệ và khả năng tấn công.
- Chưa bật RDP trong bước này. Đánh giá RDP1, debug/recovery và tác động mass erase trong một bước riêng trước khi áp dụng cho board.
- Device Key provisioning trên STM32 và secret trên Edge phải được cấp từ cùng một quy trình commissioning an toàn. Không truyền key qua MQTT/UART trong hoạt động thường ngày.
