#pragma once

#include "morgana/server/ServerTls.hpp"

#include <mbedtls/ctr_drbg.h>
#include <mbedtls/entropy.h>
#include <mbedtls/pk.h>
#include <mbedtls/ssl.h>
#include <mbedtls/x509_crt.h>

#include <mutex>

namespace morgana::server::tls {

struct ServerTls::Impl {
    std::mutex rngMutex;
    mbedtls_entropy_context entropy;
    mbedtls_ctr_drbg_context drbg;
    mbedtls_x509_crt cert;
    mbedtls_pk_context key;
    mbedtls_ssl_config conf;

    Impl();
    ~Impl();

    static int lockedRng(void* ctx, unsigned char* out, size_t len);
};

} // namespace morgana::server::tls
