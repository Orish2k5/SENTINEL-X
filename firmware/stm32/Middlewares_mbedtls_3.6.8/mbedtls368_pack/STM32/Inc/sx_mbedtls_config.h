#ifndef SX_MBEDTLS_CONFIG_H
#define SX_MBEDTLS_CONFIG_H

/*
 * SENTINEL-X minimal Mbed TLS 3.6.8 configuration.
 * Scope: generic MD/HMAC API backed by SHA-256 only.
 * This is not a TLS/X.509/PSA configuration.
 */
#define MBEDTLS_CONFIG_VERSION 0x03000000

#define MBEDTLS_MD_C
#define MBEDTLS_SHA256_C

/* mbedtls_md_hmac() allocates its MD and HMAC contexts. */
#define MBEDTLS_PLATFORM_C
#define MBEDTLS_PLATFORM_MEMORY

#endif /* SX_MBEDTLS_CONFIG_H */
