# SENTINEL-X – Mbed TLS 3.6.8 STM32 integration pack

Gói này cài **source release chính thức Mbed TLS 3.6.8** vào `firmware/stm32/Middlewares/mbedtls` của repository SENTINEL-X trên Windows 10/11.

> Lưu ý minh bạch: ZIP này là gói cài đặt/tích hợp, không nhúng lại toàn bộ source Mbed TLS. Script tải archive chính thức từ GitHub, xác minh SHA-256 trước khi giải nén, rồi thêm cấu hình tối thiểu và wrapper source cho STM32CubeIDE. Cách này giữ nguyên file gốc của upstream và tránh đóng gói nhầm hoặc thiếu thư viện.

## 1. Phiên bản và nguồn

- Repository: <https://github.com/Mbed-TLS/mbedtls>
- Release tag: `mbedtls-3.6.8`
- Upstream release page: <https://github.com/Mbed-TLS/mbedtls/releases/tag/mbedtls-3.6.8>
- Archive: `mbedtls-3.6.8.tar.bz2`
- SHA-256 bắt buộc: `bc54b818e87f49c0b3281dd85d24adaede0e63b4e822e3fbd49c005a38b9595b`
- Release commit short SHA: `82e6999`

Script sẽ dừng nếu SHA-256 không khớp.

## 2. Cài vào repository

Giải nén ZIP này ở một thư mục bất kỳ. Mở PowerShell tại thư mục chứa `Install-MbedTLS-3.6.8.ps1`, chạy:

```powershell
Set-ExecutionPolicy -Scope Process Bypass
.\Install-MbedTLS-3.6.8.ps1 -ProjectRoot "E:\duong_dan\SENTINEL-X"
```

Thay đường dẫn mẫu bằng thư mục gốc repository của bạn (thư mục có `firmware` và `protocol`).

Yêu cầu:
- Windows 10/11.
- PowerShell 5.1 hoặc PowerShell 7.
- Có kết nối Internet tới `github.com` để tải archive chính thức.
- Có `tar.exe` (Windows 10/11 thường đã có sẵn).

Có thể tải archive thủ công trước rồi truyền đường dẫn:

```powershell
.\Install-MbedTLS-3.6.8.ps1 `
  -ProjectRoot "E:\duong_dan\SENTINEL-X" `
  -ArchivePath "D:\Downloads\mbedtls-3.6.8.tar.bz2"
```

Nếu thư mục `Middlewares/mbedtls` đã tồn tại, script sẽ đổi tên thư mục hiện tại thành bản backup có timestamp rồi mới cài source mới. File `.cproject` cũng được backup trước khi chỉnh.

## 3. Cấu trúc sau khi cài

```text
firmware/stm32/
├── Middlewares/
│   └── mbedtls/
│       ├── include/mbedtls/md.h
│       ├── include/mbedtls/sha256.h
│       ├── include/mbedtls/sx_mbedtls_config.h
│       ├── library/md.c
│       ├── library/sha256.c
│       ├── library/platform.c
│       ├── library/platform_util.c
│       └── STM32/
│           ├── sx_mbedtls_md.c
│           ├── sx_mbedtls_sha256.c
│           ├── sx_mbedtls_platform.c
│           └── sx_mbedtls_platform_util.c
└── tests/mock_hal/mbedtls/md.h     # vẫn giữ nguyên, không bị thay thế
```

Bốn file trong `STM32/` chỉ là wrapper include các `.c` upstream tương ứng. Chúng giúp STM32CubeIDE biên dịch đúng các thành phần cần cho HMAC-SHA256, mà không cần đưa toàn bộ các source TLS/X.509/PSA khác vào firmware.

## 4. Cấu hình Mbed TLS được dùng

`include/mbedtls/sx_mbedtls_config.h` giới hạn cấu hình cho HMAC-SHA256 hiện tại:

- `MBEDTLS_MD_C`: generic message-digest/HMAC API.
- `MBEDTLS_SHA256_C`: SHA-256.
- `MBEDTLS_PLATFORM_C` và `MBEDTLS_PLATFORM_MEMORY`: allocator abstraction được dùng bởi MD/HMAC.

Script thêm compiler define vào cả Debug và Release:

```text
MBEDTLS_CONFIG_FILE=\"mbedtls/sx_mbedtls_config.h\"
```

Script cũng thêm include paths `Middlewares/mbedtls/include` và `Middlewares/mbedtls/library`, và Source Entry `Middlewares/mbedtls/STM32`.

Không chỉnh `sx_crypto_mbedtls.c` trong gói này. API mà file đó đang dùng (`mbedtls_md_info_from_type()` và `mbedtls_md_hmac()`) được cung cấp bởi cấu hình MD + SHA-256.

## 5. Sau khi cài: thao tác trong STM32CubeIDE

1. Mở project `firmware/stm32` trong STM32CubeIDE.
2. Nhấn chuột phải project → **Refresh**.
3. Chọn **Project → Clean**.
4. Chọn **Project → Build Project**.
5. Nếu IDE vẫn giữ index cũ: **Project → C/C++ Index → Rebuild** rồi Build lại.

Kiểm tra trong Project Explorer:
- `Middlewares/mbedtls/include/mbedtls/md.h` tồn tại.
- `Middlewares/mbedtls/library/md.c` tồn tại.
- Bốn wrapper source nằm trong `Middlewares/mbedtls/STM32` và được project nhận.

## 6. Kiểm thử HMAC

Repository có `firmware/stm32/tests/test_hmac_vector.py` và mock header dành cho host syntax-check. Tiếp tục giữ nguyên:

```text
firmware/stm32/tests/mock_hal/mbedtls/md.h
```

Mock header chỉ để syntax-check trên PC; nó không thay thế thư viện thật và không thực hiện HMAC.

Khi firmware build thành công, bước xác nhận tiếp theo là chạy đúng test vector HMAC công khai của Interface Contracts. Test vector chỉ dùng kiểm thử, **không phải deployment key**.

## 7. Quan trọng: heap STM32

Mbed TLS 3.6.8 MD/HMAC dùng cấp phát bộ nhớ cho context. Project NUCLEO-F411RE đang có heap cấu hình nhỏ trong CubeMX/linker template. Sau khi Build, kiểm tra linker map, `_Min_Heap_Size` và `ProjectManager.HeapSize` trong `.ioc`. Nếu chạy HMAC trả lỗi cấp phát hoặc hard fault, cần điều chỉnh heap có căn cứ theo map file và RAM thực tế; không tự ý bật thêm các module Mbed TLS không sử dụng.

## 8. Phạm vi và giới hạn

Gói này tích hợp **HMAC-SHA256** đang được dùng trong SENTINEL-X. Nó không tự động bật TLS client/server hoặc X.509 cho STM32. Kết nối TLS/MQTT của hệ thống đang được phân công phía ESP32/Edge; nếu sau này STM32 cần thêm chức năng khác, phải cập nhật cấu hình và source list tương ứng.

Mbed TLS 3.6.x có thời hạn hỗ trợ chính thức đến **28/03/2027** theo thông báo upstream. Đây là lựa chọn tương thích cho prototype hiện tại; cần lên kế hoạch chuyển sang nhánh/crypto stack được duy trì sau mốc đó.

Giữ nguyên file LICENSE/copyright đi kèm source upstream khi commit thư viện vào Git.

## 9. Kiểm tra nhanh thư viện trên PC trước khi nạp STM32

Gói có một known-answer test độc lập theo RFC 4231 (HMAC-SHA256 Test Case 1). Sau khi cài thư viện, chạy:

```powershell
.\Test-MbedTLS-3.6.8-HMAC.ps1 -ProjectRoot "E:\duong_dan\SENTINEL-X"
```

Yêu cầu MinGW/MSYS2 GCC nằm trong `PATH`; hoặc truyền `-Gcc "E:\msys64\ucrt64\bin\gcc.exe"`.

Kết quả mong đợi:

```text
PASS: Mbed TLS 3.6.8 HMAC-SHA256 (RFC 4231 test case 1)
```

Đây là kiểm thử trên host PC, xác nhận bốn source Mbed TLS đã cấu hình có thể compile/link và trả về HMAC đúng. Nó chưa thay thế Build cho target ARM và chưa chứng minh đã chạy trên NUCLEO-F411RE.
