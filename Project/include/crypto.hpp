#pragma once
#include "storage.hpp"
#include <memory>
#include <openssl/evp.h>

namespace sales {
using Digest = std::array<unsigned char,32>;
struct Secret {
    Digest bytes{};
    ~Secret();
};
Bytes randomBytes(std::size_t count);
bool equal(const Digest& a,const Digest& b);
class Mac {
public:
    explicit Mac(const Digest& key);
    void update(const Bytes& bytes);
    Digest finish();
private:
    std::unique_ptr<EVP_MAC,decltype(&EVP_MAC_free)> algorithm_;
    std::unique_ptr<EVP_MAC_CTX,decltype(&EVP_MAC_CTX_free)> context_;
};
Digest hmac(const Digest& key,const Bytes& message);
}
