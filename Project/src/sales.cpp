#include "sales.hpp"
#include "integrity.hpp"
#include <openssl/crypto.h>
#include <fstream>
#include <limits>
#include <stdexcept>
#include <utility>

namespace sales {
Store::Store(std::filesystem::path file,const Digest& key,std::uint8_t kind):file_(std::move(file)),key_(key),kind_(kind) {}
Store::~Store(){OPENSSL_cleanse(key_.data(),key_.size());}
void Store::save(const Source& source) const {
    writeSigned(file_,key_,kind_,source);
}
void Store::scan(const Sink& sink) const {
    readVerified(file_,key_,kind_,sink);
}
void Store::create() {
    if (std::filesystem::exists(file_)) throw std::runtime_error("Файл уже существует; перезапись запрещена");
    save([](const Sink&){});
}
std::optional<Sale> Store::find(std::uint64_t id) const {
    std::optional<Sale> result;
    scan([&](const Sale& s){if (s.id==id) result=s;}); return result;
}
void Store::add(const Sale& s) {
    validate(s);
    if (find(s.id)) throw std::runtime_error("Идентификатор уже существует");
    save([&](const Sink& emit){scan(emit); emit(s);});
}
void Store::edit(std::uint64_t id,const Sale& replacement) {
    validate(replacement);
    if (replacement.id!=id) throw std::runtime_error("Изменение ключа запрещено");
    if (!find(id)) throw std::runtime_error("Запись не найдена");
    save([&](const Sink& emit){scan([&](const Sale& s){emit(s.id==id?replacement:s);});});
}
void Store::erase(std::uint64_t id) {
    if (!find(id)) throw std::runtime_error("Запись не найдена");
    save([&](const Sink& emit){scan([&](const Sale& s){if (s.id!=id) emit(s);});});
}
void checkPeriod(const std::string& from,const std::string& to) {
    if (!validTimestamp(from)||!validTimestamp(to)||from>to) throw std::runtime_error("Неверный период");
}
void Store::select(const Store& dest,const std::string& category,const std::string& from,const std::string& to) const {
    checkPeriod(from,to);
    if (std::filesystem::weakly_canonical(file_)==std::filesystem::weakly_canonical(dest.file_) ||
        (std::filesystem::exists(dest.file_) && std::filesystem::equivalent(file_,dest.file_)))
        throw std::runtime_error("Второй файл должен отличаться от исходного");
    dest.save([&](const Sink& emit){scan([&](const Sale& s){
        if ((category.empty()||s.category==category)&&s.timestamp>=from&&s.timestamp<=to) emit(s);
    });});
}
std::uint64_t Store::revenue(const std::string& from,const std::string& to) const {
    checkPeriod(from,to); std::uint64_t total=0;
    scan([&](const Sale& s){if (s.timestamp>=from&&s.timestamp<=to) {
        if (total>std::numeric_limits<std::uint64_t>::max()-s.total) throw std::runtime_error("Переполнение выручки");
        total+=s.total;
    }}); return total;
}
}
