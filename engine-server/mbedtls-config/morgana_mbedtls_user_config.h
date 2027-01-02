#pragma once

#define MBEDTLS_THREADING_C
#if defined(_WIN32)
#define MBEDTLS_THREADING_ALT
#else
#define MBEDTLS_THREADING_PTHREAD
#endif
// Avoid non-atomic mul_count++ benchmark counter in ecp.c during concurrent TLS handshakes.
#undef MBEDTLS_SELF_TEST
