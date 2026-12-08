#pragma once
#include "OtaSha256.h"
#include <mbedtls/sha256.h>

namespace OtaSha256 {
// Same incremental SHA-256 primitive for staged PSRAM and streamed TFTs.
class Context {
public:
    Context() { mbedtls_sha256_init(&ctx_); }
    ~Context() { mbedtls_sha256_free(&ctx_); }
    Context(const Context&) = delete;
    Context& operator=(const Context&) = delete;
    bool begin() { return mbedtls_sha256_starts(&ctx_, 0) == 0; }
    bool update(const uint8_t* data, size_t size) {
        return mbedtls_sha256_update(&ctx_, data, size) == 0;
    }
    bool finish(uint8_t digest[DigestSize]) {
        const bool ok = mbedtls_sha256_finish(&ctx_, digest) == 0;
        mbedtls_sha256_free(&ctx_);
        mbedtls_sha256_init(&ctx_);
        return ok;
    }
private:
    mbedtls_sha256_context ctx_{};
};
}
