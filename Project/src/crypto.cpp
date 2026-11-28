#include "crypto.hpp"
#include <openssl/core_names.h>
#include <openssl/crypto.h>
#include <openssl/rand.h>
#include <stdexcept>

namespace sales {
Secret::~Secret(){OPENSSL_cleanse(bytes.data(),bytes.size());}
Bytes randomBytes(std::size_t count) {
    if (count>1024) throw std::runtime_error("Слишком длинный запрос случайных данных");
    Bytes b(count);
    if (RAND_bytes(b.data(),static_cast<int>(count))!=1) throw std::runtime_error("Ошибка генератора случайных чисел");
    return b;
}
bool equal(const Digest& a,const Digest& b){return CRYPTO_memcmp(a.data(),b.data(),a.size())==0;}
Mac::Mac(const Digest& key):algorithm_(EVP_MAC_fetch(nullptr,"HMAC",nullptr),EVP_MAC_free),
    context_(algorithm_?EVP_MAC_CTX_new(algorithm_.get()):nullptr,EVP_MAC_CTX_free) {
    char digest[]="SHA256";
    OSSL_PARAM params[]={OSSL_PARAM_construct_utf8_string(OSSL_MAC_PARAM_DIGEST,digest,0),OSSL_PARAM_construct_end()};
    if (!context_ || EVP_MAC_init(context_.get(),key.data(),key.size(),params)!=1)
        throw std::runtime_error("Ошибка инициализации HMAC");
}
void Mac::update(const Bytes& b) {
    if (EVP_MAC_update(context_.get(),b.data(),b.size())!=1) throw std::runtime_error("Ошибка вычисления HMAC");
}
Digest Mac::finish(){
    Digest result{}; std::size_t size=0;
    if (EVP_MAC_final(context_.get(),result.data(),&size,result.size())!=1 || size!=result.size())
        throw std::runtime_error("Ошибка завершения HMAC");
    return result;
}
Digest hmac(const Digest& key,const Bytes& b){Mac m(key);m.update(b);return m.finish();}
}
