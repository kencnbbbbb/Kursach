#include "integrity.hpp"
#include <algorithm>
#include <fstream>
#include <stdexcept>

namespace sales {
static Digest asDigest(const Bytes& bytes){
    Digest d{}; if(bytes.size()!=d.size()) throw std::runtime_error("Неверная длина HMAC");
    std::copy(bytes.begin(),bytes.end(),d.begin());return d;
}
static Digest recordTag(const Digest& key,const Bytes& header,const Bytes& payload) {
    Bytes message={'r','e','c','o','r','d',0};
    message.insert(message.end(),header.begin()+24,header.end());
    message.insert(message.end(),payload.begin(),payload.end());return hmac(key,message);
}
void writeSigned(const std::filesystem::path& file,const Digest& key,std::uint8_t kind,const Source& source) {
    if(kind>1) throw std::runtime_error("Неверное назначение файла");
    std::uint64_t count=0;
    source([&](const Sale& s){validate(s);if(++count>1000000) throw std::runtime_error("Слишком много записей");});
    Bytes header={'S','S','A','L','E','S','0','1',kind,0,0,0,0,0,0,0};putNumber(header,count,8);
    auto nonce=randomBytes(16);header.insert(header.end(),nonce.begin(),nonce.end());
    atomicWrite(file,[&](std::ostream& out){
        Mac mac(key);mac.update(header);writeExact(out,header);std::uint64_t written=0;
        source([&](const Sale& s){
            auto payload=encode(s);auto tag=recordTag(key,header,payload);
            payload.insert(payload.end(),tag.begin(),tag.end());mac.update(payload);writeExact(out,payload);++written;
        });
        if(written!=count) throw std::runtime_error("Набор изменился во время записи");
        auto tag=mac.finish();writeExact(out,Bytes(tag.begin(),tag.end()));
    });
}
void readVerified(const std::filesystem::path& file,const Digest& key,std::uint8_t kind,const Sink& sink) {
    if(std::filesystem::is_symlink(file)||!std::filesystem::is_regular_file(file))
        throw std::runtime_error("Файл отсутствует, недоступен или является ссылкой");
    std::ifstream in(file,std::ios::binary);auto header=readExact(in,HeaderSize);
    if(std::string(header.begin(),header.begin()+8)!="SSALES01"||header[8]!=kind||
       !std::all_of(header.begin()+9,header.begin()+16,[](unsigned char c){return c==0;}))
        throw std::runtime_error("Неверный формат или назначение файла");
    std::size_t p=16;auto count=getNumber(header,p,8);
    if(count>1000000 || std::filesystem::file_size(file)!=HeaderSize+count*SignedRecordSize+32)
        throw std::runtime_error("Неверная длина файла или число записей");
    // Первый проход проверяет весь снимок до выдачи данных прикладному коду.
    Mac mac(key);mac.update(header);
    for(std::uint64_t i=0;i<count;++i) {
        auto bytes=readExact(in,SignedRecordSize);mac.update(bytes);
        Bytes payload(bytes.begin(),bytes.begin()+PayloadSize);
        if(!equal(recordTag(key,header,payload),asDigest(Bytes(bytes.begin()+PayloadSize,bytes.end()))))
            throw std::runtime_error("Нарушена целостность транзакции № "+std::to_string(i+1));
        decode(payload);
    }
    if(!equal(mac.finish(),asDigest(readExact(in,32)))) throw std::runtime_error("Нарушена целостность файла: порядок или состав записей");
    in.clear();in.seekg(static_cast<std::streamoff>(HeaderSize));
    if(!in) throw std::runtime_error("Ошибка позиционирования файла");
    for(std::uint64_t i=0;i<count;++i) {
        auto bytes=readExact(in,SignedRecordSize);Bytes payload(bytes.begin(),bytes.begin()+PayloadSize);
        if(!equal(recordTag(key,header,payload),asDigest(Bytes(bytes.begin()+PayloadSize,bytes.end()))))
            throw std::runtime_error("Файл изменился во время чтения");
        sink(decode(payload));
    }
}
}
