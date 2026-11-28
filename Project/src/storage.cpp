#include "storage.hpp"
#include <fstream>
#include <stdexcept>
#include <system_error>
#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#else
#include <fcntl.h>
#include <unistd.h>
#endif

namespace sales {
void putNumber(Bytes& b, std::uint64_t n, unsigned width) {
    if (!width || width>8 || (width<8 && (n>>(width*8U))!=0))
        throw std::runtime_error("Число не помещается в поле бинарного формата");
    for (unsigned i=0; i<width; ++i) { b.push_back(static_cast<unsigned char>(n & 255U)); n >>= 8U; }
}
std::uint64_t getNumber(const Bytes& b, std::size_t& p, unsigned width) {
    if (!width || width > 8 || p > b.size() || width > b.size() - p)
        throw std::runtime_error("Неполная запись");
    std::uint64_t n=0;
    for (unsigned i=0; i<width; ++i) n |= static_cast<std::uint64_t>(b[p++]) << (8U*i);
    return n;
}
static void putText(Bytes& b, const std::string& s, std::size_t width) {
    b.insert(b.end(),s.begin(),s.end()); b.insert(b.end(),width-s.size(),0);
}
static std::string getText(const Bytes& b, std::size_t& p, std::size_t width, bool padded=true) {
    std::string s; bool zero=false;
    for (std::size_t i=0;i<width;++i) {
        unsigned char c=b.at(p++);
        if (padded && c==0) zero=true;
        else { if (zero) throw std::runtime_error("Неверное заполнение текстового поля"); s+=static_cast<char>(c); }
    }
    return s;
}
Bytes encode(const Sale& s) {
    validate(s); Bytes b; b.reserve(PayloadSize);
    putNumber(b,s.id,8); putText(b,s.timestamp,19); putText(b,s.product,64); putText(b,s.category,32);
    putNumber(b,s.quantity,4); putNumber(b,s.unitPrice,8); putNumber(b,s.total,8); putNumber(b,s.payment,1);
    return b;
}
Sale decode(const Bytes& b) {
    if (b.size()!=PayloadSize) throw std::runtime_error("Неверная длина записи");
    std::size_t p=0; Sale s;
    s.id=getNumber(b,p,8); s.timestamp=getText(b,p,19,false); s.product=getText(b,p,64);
    s.category=getText(b,p,32); s.quantity=static_cast<std::uint32_t>(getNumber(b,p,4));
    s.unitPrice=getNumber(b,p,8); s.total=getNumber(b,p,8); s.payment=static_cast<std::uint8_t>(getNumber(b,p,1));
    validate(s); return s;
}
Bytes readExact(std::istream& in, std::size_t size) {
    Bytes b(size);
    if (!in.read(reinterpret_cast<char*>(b.data()),static_cast<std::streamsize>(size)))
        throw std::runtime_error("Ошибка чтения: файл повреждён или неполон");
    return b;
}
void writeExact(std::ostream& out, const Bytes& b) {
    if (!out.write(reinterpret_cast<const char*>(b.data()),static_cast<std::streamsize>(b.size())))
        throw std::runtime_error("Ошибка записи файла");
}
void atomicWrite(const std::filesystem::path& path, const std::function<void(std::ostream&)>& writer) {
    auto tmp=path; tmp+=".tmp";
    if (std::filesystem::is_symlink(path)) throw std::runtime_error("Символьная ссылка вместо файла запрещена");
#ifdef _WIN32
    HANDLE h=CreateFileW(tmp.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    if (h==INVALID_HANDLE_VALUE) throw std::runtime_error("Временный файл занят или недоступен");
    CloseHandle(h);
#else
    int fd=::open(tmp.c_str(),O_WRONLY|O_CREAT|O_EXCL,0600);
    if (fd<0) throw std::runtime_error("Временный файл занят или недоступен");
    ::close(fd);
#endif
    try {
        std::ofstream out(tmp,std::ios::binary|std::ios::trunc);
        if (!out) throw std::runtime_error("Не удалось открыть временный файл");
        writer(out); out.flush();
        if (!out) throw std::runtime_error("Ошибка сохранения временного файла");
        out.close(); if (!out) throw std::runtime_error("Ошибка закрытия временного файла");
#ifdef _WIN32
        h=CreateFileW(tmp.c_str(),GENERIC_WRITE,0,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
        if (h==INVALID_HANDLE_VALUE) throw std::runtime_error("Ошибка синхронизации");
        const bool synced=FlushFileBuffers(h)!=0; CloseHandle(h);
        if (!synced || !MoveFileExW(tmp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))
            throw std::runtime_error("Ошибка безопасной замены файла");
#else
        fd=::open(tmp.c_str(),O_RDONLY);
        if (fd<0) throw std::runtime_error("Ошибка открытия для синхронизации");
        int rc=::fsync(fd); ::close(fd);
        if (rc!=0) throw std::runtime_error("Ошибка синхронизации");
        std::filesystem::rename(tmp,path);
        auto parent=path.parent_path().empty()?std::filesystem::path("."):path.parent_path();
        fd=::open(parent.c_str(),O_RDONLY);
        if (fd<0) throw std::runtime_error("Не удалось синхронизировать каталог");
        rc=::fsync(fd); ::close(fd);
        if (rc!=0) throw std::runtime_error("Не удалось синхронизировать каталог");
#endif
    } catch (...) { std::error_code ec; std::filesystem::remove(tmp,ec); throw; }
}
}
