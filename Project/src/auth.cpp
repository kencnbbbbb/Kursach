#include "auth.hpp"
#include <algorithm>
#include <fstream>
#include <openssl/crypto.h>
#include <stdexcept>

namespace sales {
static Secret derive(const std::string& password,const Bytes& salt,unsigned rounds) {
    Secret result;
    if (password.size()>128 || PKCS5_PBKDF2_HMAC(password.data(),static_cast<int>(password.size()),salt.data(),
        static_cast<int>(salt.size()),static_cast<int>(rounds),EVP_sha256(),32,result.bytes.data())!=1)
        throw std::runtime_error("Ошибка выработки ключа");
    return result;
}
static Digest verifier(const Digest& root,const std::string& user) {
    Bytes b={'a','u','t','h',0};b.insert(b.end(),user.begin(),user.end());return hmac(root,b);
}
static Secret dataKey(const Digest& root){Secret s;s.bytes=hmac(root,{'s','a','l','e','s',0});return s;}
Secret setup(const std::filesystem::path& file,const std::string& user,const std::string& password) {
    if (std::filesystem::exists(file)) throw std::runtime_error("Учётные данные уже настроены");
    if (!validText(user,31) || !validText(password,128) || password.size()<12)
        throw std::runtime_error("Логин: 1–31 байт; пароль: 12–128 байт UTF-8 без крайних пробелов и управляющих символов");
    auto salt=randomBytes(16); auto root=derive(password,salt,Iterations); auto check=verifier(root.bytes,user);
    Bytes b={'S','A','U','T','H','0','0','1'}; b.insert(b.end(),salt.begin(),salt.end());
    putNumber(b,Iterations,4);b.insert(b.end(),user.begin(),user.end());b.insert(b.end(),32-user.size(),0);
    b.insert(b.end(),check.begin(),check.end());
    atomicWrite(file,[&](std::ostream& out){writeExact(out,b);});return dataKey(root.bytes);
}
Secret login(const std::filesystem::path& file,const std::string& user,const std::string& password) {
    if (std::filesystem::is_symlink(file)||!std::filesystem::is_regular_file(file)||std::filesystem::file_size(file)!=92)
        throw std::runtime_error("Неверный формат учётных данных");
    std::ifstream in(file,std::ios::binary);auto b=readExact(in,92);
    if (std::string(b.begin(),b.begin()+8)!="SAUTH001") throw std::runtime_error("Неверный формат учётных данных");
    std::size_t p=24;auto rounds=getNumber(b,p,4);
    if (rounds!=Iterations) throw std::runtime_error("Неверные параметры проверки пароля");
    std::string stored;bool zero=false;
    for (p=28;p<60;++p){if (!b[p]) zero=true; else {if(zero) throw std::runtime_error("Повреждены учётные данные");stored+=static_cast<char>(b[p]);}}
    if (!validText(stored,31)) throw std::runtime_error("Повреждены учётные данные");
    Bytes salt(b.begin()+8,b.begin()+24);auto root=derive(password,salt,static_cast<unsigned>(rounds));
    Digest expected{};std::copy(b.begin()+60,b.end(),expected.begin());auto actual=verifier(root.bytes,user);
    if (!equal(actual,expected)||user!=stored) throw std::runtime_error("Неверные учётные данные");
    return dataKey(root.bytes);
}
DirectoryLock::DirectoryLock(const std::filesystem::path& dir):path_(dir/"session.lock") {
    if (std::filesystem::is_symlink(dir)) throw std::runtime_error("Каталог данных не должен быть ссылкой");
    std::filesystem::create_directories(dir);
    if (!std::filesystem::create_directory(path_)) throw std::runtime_error("Каталог данных занят; проверьте session.lock");
}
DirectoryLock::~DirectoryLock(){std::error_code ec;std::filesystem::remove(path_,ec);}
}
