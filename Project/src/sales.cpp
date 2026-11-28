#include "sales.hpp"
#include <fstream>
#include <limits>
#include <stdexcept>

namespace sales {
Store::Store(std::filesystem::path file):file_(std::move(file)) {}
void Store::save(const Source& source) const {
    std::uint64_t count=0;
    source([&](const Sale& s){validate(s); ++count;});
    atomicWrite(file_,[&](std::ostream& out){
        Bytes h={'S','S','A','L','E','S','0','0'}; putNumber(h,count,8); writeExact(out,h);
        source([&](const Sale& s){writeExact(out,encode(s));});
    });
}
void Store::scan(const Sink& sink) const {
    std::ifstream in(file_,std::ios::binary);
    if (!in) throw std::runtime_error("Файл отсутствует или недоступен");
    auto h=readExact(in,16);
    if (std::string(h.begin(),h.begin()+8)!="SSALES00") throw std::runtime_error("Неверный формат файла");
    std::size_t p=8; auto count=getNumber(h,p,8);
    if (count>1000000 || std::filesystem::file_size(file_)!=16+count*PayloadSize)
        throw std::runtime_error("Неверная длина файла");
    for (std::uint64_t i=0;i<count;++i) sink(decode(readExact(in,PayloadSize)));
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
    if (std::filesystem::absolute(file_).lexically_normal()==std::filesystem::absolute(dest.file_).lexically_normal())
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
