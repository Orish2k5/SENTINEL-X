/*
 * Minimal Mbed TLS 3.6.2 configuration for SENTINEL-X (STM32F411RE).
 * Only SHA-256 + HMAC (via the generic MD layer) are enabled.
 * Sources compiled: library/md.c sha256.c platform_util.c constant_time.c
 */
#ifndef MBEDTLS_CONFIG_H
#define MBEDTLS_CONFIG_H

#define MBEDTLS_MD_C
#define MBEDTLS_SHA256_C
#define MBEDTLS_SHA256_SMALLER
#define MBEDTLS_NO_PLATFORM_ENTROPY
#define MBEDTLS_NO_UDBL_DIVISION

#endif /* MBEDTLS_CONFIG_H */
