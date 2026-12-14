# SENTINEL-X – Token Bucket Rate Limiter Patch

## Phạm vi

Patch này bổ sung Token Bucket Rate Limiter độc lập, nối vào callback `SX_Platform_AT24C256_RateLimitAllow()` hiện có. Patch không thay đổi kiến trúc output/actuator, `main.c`, `.ioc`, EnvelopeV1, payload `SET_OUTPUT`/`SET_LEVEL`, hoặc Interface Contracts.

## Cấu trúc

```text
SENTINEL-X_RateLimiter_Patch/
├── Apply-RateLimiter.ps1
├── README_VI.md
├── docs/
│   └── RATE_LIMITER_DESIGN.md
└── payload/firmware/stm32/
    ├── App/policy/Inc/sx_rate_limiter.h
    ├── App/policy/Src/sx_rate_limiter.c
    └── tests/test_rate_limiter.c
```

## Cách áp dụng

1. Commit/stash thay đổi local hiện tại hoặc sao lưu project.
2. Giải nén ZIP patch vào một thư mục riêng.
3. Mở PowerShell tại thư mục gốc repository SENTINEL-X.
4. Chạy:

```powershell
Set-ExecutionPolicy -Scope Process Bypass
& "<PATCH_FOLDER>\Apply-RateLimiter.ps1" -ProjectRoot "E:\Đồ_án_ngành_KTMT\Sentinel-X"
```

Script chỉ áp dụng nếu tìm thấy đúng stub deny-by-default và đúng hai include path `App/storage/Inc` trong `.cproject` (Debug/Release). Script tạo backup cho bốn file hiện hữu trước khi sửa.

## Kiểm thử

Tại thư mục gốc SENTINEL-X:

```powershell
Set-ExecutionPolicy -Scope Process Bypass
.\firmware\stm32\tests\run_host_tests.ps1
```

Host test runner tự phát hiện `App/policy/Src/sx_rate_limiter.c` và `tests/test_rate_limiter.c`. Nó cũng chạy các bài test core, hardware-driver và Python HMAC vector hiện có.

Sau đó trong STM32CubeIDE:

- Refresh project (F5).
- Project → Clean.
- Project → Build Project.

## Hành vi token bucket

- Rate lấy từ `PolicyV1.max_commands_per_second`, hợp lệ 1..20.
- Bucket capacity bằng một giây allowance (rate token).
- Bucket khởi tạo đầy ở lần gọi hợp lệ đầu tiên sau init.
- Refill liên tục theo rate; mỗi command callback tiêu thụ một token.
- Rate giảm: balance bị clamp theo capacity mới.
- Rate tăng: giữ nguyên balance, không cấp burst miễn phí.
- Tick `uint32_t` xử lý rollover bằng phép trừ unsigned.
- Invalid rate/NULL limiter: từ chối.
- Bucket là RAM volatile và khởi tạo lại đầy sau MCU reboot; không thay thế anti-replay journal.

## Lưu ý an toàn

Key provider vẫn deny-by-default. Do đó việc tích hợp rate limiter không cấp quyền điều khiển command nếu thiết bị chưa có key hợp lệ và policy hợp lệ. Đây không phải commissioning patch.

Không đưa test key công khai vào deployment. Không thay đổi output/actuator vì nhóm chưa chốt kiến trúc đó.
