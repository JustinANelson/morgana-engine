#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#ifdef OPTIONAL
#undef OPTIONAL
#endif

#ifdef __cplusplus
extern "C" {
#endif

typedef struct mbedtls_threading_mutex_t {
    CRITICAL_SECTION cs;
    int valid;
} mbedtls_threading_mutex_t;

#ifdef __cplusplus
}
#endif
