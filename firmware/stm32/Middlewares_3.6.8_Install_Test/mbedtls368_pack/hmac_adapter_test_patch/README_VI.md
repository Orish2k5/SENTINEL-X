# SENTINEL-X – HMAC adapter test patch

## Phạm vi

Gói này bổ sung một bài host test gọi **trực tiếp** adapter hiện có `sx_crypto_mbedtls.c` và các wrapper Mbed TLS 3.6.8. Bài test dùng public interoperability vector `SX-HMAC-001` trong `protocol/envelope_v1/test-vectors/envelope_v1_hmac.json`.

Gói này KHÔNG sửa kiến trúc output/actuator, không thay đổi Envelope, không sửa firmware runtime và không provisioning device key.

## Cách áp dụng

Giải nén gói tại thư mục tạm. Copy nội dung cây `firmware/` trong gói vào thư mục gốc repository SENTINEL-X, giữ nguyên relative paths. Hai file được bổ sung:

1. `firmware/stm32/Middlewares_mbedtls_3.6.8_Installer/mbedtls368_pack/Tests/test_sx_crypto_adapter.c`
2. `firmware/stm32/Middlewares_mbedtls_3.6.8_Installer/mbedtls368_pack/Test_SX_Crypto_Adapter.ps1`

Không đưa `test_sx_crypto_adapter.c` vào `Core/Src`, `App/*/Src` hoặc source list của firmware. Đây là host test chạy trên Windows/PC.

## Chạy test

Mở PowerShell tại thư mục gốc SENTINEL-X:

```powershell
$ProjectRoot = (Get-Location).Path
$TestScript = Join-Path $ProjectRoot 'firmware\stm32\Middlewares_mbedtls_3.6.8_Installer\mbedtls368_pack\Test_SX_Crypto_Adapter.ps1'

Set-ExecutionPolicy -Scope Process Bypass
& $TestScript -ProjectRoot $ProjectRoot
```

Yêu cầu:
- Mbed TLS 3.6.8 đã được cài ở `firmware/stm32/Middlewares/mbedtls`.
- MinGW-w64/MSYS2 native GCC có trong PATH, hoặc truyền `-Gcc 'D:\path\to\gcc.exe'`.

Script tạo thư mục build trong `%TEMP%`, không tạo `.exe` trong source tree.

## Các kiểm tra

- Phiên bản Mbed TLS phải là 3.6.8.
- Vector đúng phải được chấp nhận.
- Thay một bit trong authenticated bytes phải bị từ chối.
- Thay một bit trong received tag phải bị từ chối.
- Callback mà App Core sử dụng phải chấp nhận vector đúng.
- Key không đủ 32 byte và key NULL phải bị từ chối.

Kết quả mong đợi:

```text
SENTINEL-X Mbed TLS adapter tests: 10 checks, 0 failures
PASS: real sx_crypto_mbedtls adapter with protocol vector SX-HMAC-001
```

## Giới hạn bằng chứng

Bài test này chạy trên PC, dùng GCC native và Mbed TLS source trong repo. Nó xác minh thuật toán và adapter ở host; không thay thế build ARM, test trên STM32F411RE, profiling stack/heap hoặc commissioning device key.

Public test key trong vector chỉ dùng interoperability test, tuyệt đối không dùng cho deployment.
