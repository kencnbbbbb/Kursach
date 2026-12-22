#include "auth.hpp"
#include "integrity.hpp"
#include "query.hpp"
#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <limits>
#include <random>
#include <stdexcept>
#include <string>
#ifndef _WIN32
#include <unistd.h>
#endif

using namespace sales;
static unsigned checks=0;
static void check(bool ok,const std::string& name){if(!ok)throw std::runtime_error(name);++checks;std::cout<<"PASS "<<name<<'\n';}
template<class F> static bool rejected(F f){try{f();return false;}catch(const std::exception&){return true;}}
static Bytes bytes(const std::filesystem::path& p){std::ifstream in(p,std::ios::binary);return Bytes(std::istreambuf_iterator<char>(in),{});}
static void raw(const std::filesystem::path& p,const Bytes& b){std::ofstream out(p,std::ios::binary);writeExact(out,b);}
static Sale sale(std::uint64_t id=1){return {id,"2026-11-29 10:00:00","Тест","Техника",1,100,100,1};}
#ifdef _WIN32
int wmain(int argc,wchar_t** argv){
    using Argument=std::wstring;
    const Argument crashWrite=L"--crash-write";
#else
int main(int argc,char** argv){
    using Argument=std::string;
    const Argument crashWrite="--crash-write";
#endif
    if(argc==3&&Argument(argv[1])==crashWrite){
        atomicWrite(std::filesystem::path(argv[2]),[](std::ostream& out){writeExact(out,{1,2,3});out.flush();std::_Exit(73);});
        return 2;
    }
    auto dir=std::filesystem::temp_directory_path()/std::filesystem::path("sales-audit-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    try{
        DirectoryLock lock(dir);Secret key;auto random=randomBytes(32);std::copy(random.begin(),random.end(),key.bytes.begin());
        Bytes data{1,2,3};std::size_t offset=std::numeric_limits<std::size_t>::max();
        check(rejected([&]{getNumber(data,offset,2);}),"offset SIZE_MAX rejected without overflow");
        check(offset==std::numeric_limits<std::size_t>::max(),"failed read preserves offset");
        offset=data.size();check(rejected([&]{getNumber(data,offset,1);}),"read past end rejected");
        offset=0;check(rejected([&]{getNumber(data,offset,9);}),"width greater than eight rejected");
        check(rejected([&]{getNumber(data,offset,0);}),"zero read width rejected");
        check(rejected([&]{putNumber(data,1,0);}),"zero write width rejected");
        check(rejected([&]{putNumber(data,1,9);}),"oversized write width rejected");
        check(rejected([&]{putNumber(data,256,1);}),"integer truncation rejected");
        check(data==Bytes({1,2,3}),"failed integer encoding preserves output");
        std::mt19937_64 rng(20261129);
        bool roundTrips=true;
        for(unsigned i=0;i<2000;++i){
            auto s=sale(rng()|1ULL);s.quantity=static_cast<std::uint32_t>(1+rng()%MaxQuantity);
            s.unitPrice=1+rng()%MaxPrice;s.total=s.quantity*s.unitPrice;s.payment=static_cast<std::uint8_t>(1+rng()%3);
            roundTrips=roundTrips&&encode(decode(encode(s)))==encode(s);
        }
        check(roundTrips,"2000 valid randomized codec round trips");
        unsigned decoderCases=0;
        for(unsigned i=0;i<2000;++i){
            Bytes b(PayloadSize);for(auto& value:b)value=static_cast<unsigned char>(rng());
            try{auto s=decode(b);if(encode(s)!=b)throw std::logic_error("accepted random record is not canonical");}catch(const std::runtime_error&){}
            ++decoderCases;
        }
        check(decoderCases==2000,"2000 malformed randomized records processed");
        auto limit=sale(UINT64_MAX);limit.quantity=MaxQuantity;limit.unitPrice=MaxPrice;limit.total=limit.quantity*limit.unitPrice;
        check(encode(decode(encode(limit)))==encode(limit),"maximum field values round trip");
        auto bad=limit;bad.id=0;check(rejected([&]{validate(bad);}),"zero ID rejected");
        bad=limit;bad.quantity=MaxQuantity+1;check(rejected([&]{validate(bad);}),"excess quantity rejected");
        bad=limit;bad.unitPrice=MaxPrice+1;check(rejected([&]{validate(bad);}),"excess unit price rejected");
        bad=limit;bad.product=std::string(64,'a');check(rejected([&]{validate(bad);}),"oversized product rejected");
        bad=limit;bad.category=std::string(32,'a');check(rejected([&]{validate(bad);}),"oversized category rejected");
        bad=limit;bad.payment=4;check(rejected([&]{validate(bad);}),"unknown payment rejected");
        check(validTimestamp("2000-02-29 23:59:59")&&!validTimestamp("2100-02-29 00:00:00")&&
              !validTimestamp("1969-12-31 23:59:59")&&validTimestamp("9999-12-31 23:59:59"),"calendar century and year boundaries");
        check(money("1000000000.00")==MaxPrice&&money("999999999.99")==MaxPrice-1,"maximum monetary values");
        bool invalidMoney=true;for(const auto& s:{"-1","+1","nan","1e2",".5","1.","1.234"," 1","1,50","18446744073709551616"})invalidMoney=invalidMoney&&rejected([&]{money(s);});
        check(invalidMoney,"ten malformed money strings rejected");
        bool unicode=true;for(const auto& s:{std::string("\0",1),std::string("\x1b",1),std::string("\xc0\xaf",2),std::string("\xed\xa0\x80",3),std::string("\xf4\x90\x80\x80",4),std::string("\xc2\x80",2),std::string("\xe2\x80\xae",3)})unicode=unicode&&!validText(s,63);
        check(unicode,"invalid UTF8 controls surrogate and bidi override rejected");
        auto a=sale(30),b=sale(10),c=sale(20);a.product="C";b.product="A";c.product="B";
        a.category="A";b.category="B";c.category="A";a.unitPrice=a.total=300;b.unitPrice=b.total=100;c.unitPrice=c.total=200;
        b.timestamp="2026-11-28 10:00:00";c.timestamp="2026-11-30 10:00:00";
        auto path=dir/"sales.bin";writeSigned(path,key.bytes,0,[&](const Sink& emit){emit(a);emit(b);emit(c);});
        Store store(path,key.bytes),second(dir/"selected.bin",key.bytes,1);auto original=bytes(path);
        const std::vector<std::vector<std::uint64_t>> orders={{10,20,30},{10,30,20},{10,20,30},{20,30,10},{10,20,30}};
        for(int field=1;field<=5;++field)for(bool descending:{false,true}){
            auto expected=orders[static_cast<std::size_t>(field-1)];if(descending)std::reverse(expected.begin(),expected.end());
            std::vector<std::uint64_t> actual;sorted(store,static_cast<SortField>(field),descending,[&](const Sale& s){actual.push_back(s.id);});
            check(actual==expected,"exact sort order field "+std::to_string(field)+(descending?" descending":" ascending"));
        }
        check(bytes(path)==original,"all sorts preserve source bytes");
        check(rejected([&]{sorted(store,static_cast<SortField>(0),false,[](const Sale&){});}),"invalid sort field rejected");
        std::vector<std::uint64_t> ids;filtered(store,"A",a.timestamp,a.timestamp,300,[&](const Sale& s){ids.push_back(s.id);});
        check(ids==std::vector<std::uint64_t>{30},"inclusive time and amount filter boundaries");
        check(store.revenue(a.timestamp,a.timestamp)==300,"inclusive revenue boundary");
        store.select(second,"absent","2026-01-01 00:00:00","2026-12-31 23:59:59");unsigned selected=0;second.scan([&](const Sale&){++selected;});
        check(selected==0&&std::filesystem::file_size(dir/"selected.bin")==72,"valid empty second file");
        Store same(path,key.bytes,1);check(rejected([&]{store.select(same,"",a.timestamp,c.timestamp);}),"same destination rejected");
        std::filesystem::create_hard_link(path,dir/"hard.bin");Store hard(dir/"hard.bin",key.bytes,1);
        check(rejected([&]{store.select(hard,"",a.timestamp,c.timestamp);}),"hard linked destination rejected");
        std::error_code ec;std::filesystem::create_directory_symlink(dir,dir/"alias",ec);
        if(!ec){Store alias(dir/"alias"/"sales.bin",key.bytes,1);check(rejected([&]{store.select(alias,"",a.timestamp,c.timestamp);}),"symlinked parent alias rejected");}
        else std::cout<<"SKIP directory symlink creation not permitted by host\n";
        check(bytes(path)==original,"alias export attempts preserve source");
        unsigned flips=0;for(std::size_t i=0;i<original.size();++i){auto changed=original;changed[i]^=1;raw(dir/"bad.bin",changed);unsigned emitted=0;
            if(!rejected([&]{readVerified(dir/"bad.bin",key.bytes,0,[&](const Sale&){++emitted;});})||emitted)throw std::runtime_error("undetected byte mutation");++flips;}
        check(flips==original.size(),"every byte mutation rejected before output: "+std::to_string(flips));
        unsigned cuts=0;for(std::size_t size=0;size<original.size();++size){raw(dir/"bad.bin",Bytes(original.begin(),original.begin()+static_cast<std::ptrdiff_t>(size)));
            if(!rejected([&]{readVerified(dir/"bad.bin",key.bytes,0,[](const Sale&){});}))throw std::runtime_error("undetected truncation");++cuts;}
        check(cuts==original.size(),"every truncation rejected: "+std::to_string(cuts));
        const std::string pass="Synthetic-audit-only-2026";setup(dir/"credentials.bin","auditor",pass);auto auth=bytes(dir/"credentials.bin");unsigned changes=0;
        for(std::size_t i=0;i<auth.size();++i){auto changed=auth;changed[i]^=1;raw(dir/"bad-auth.bin",changed);
            if(!rejected([&]{login(dir/"bad-auth.bin","auditor",pass);}))throw std::runtime_error("undetected credential mutation");++changes;}
        check(changes==92,"all 92 credential byte mutations rejected");
        auto overflow=dir/"overflow.bin";writeSigned(overflow,key.bytes,0,[&](const Sink& emit){for(std::uint64_t i=1;i<=200;++i){auto s=limit;s.id=i;emit(s);}});
        Store big(overflow,key.bytes);check(rejected([&]{big.revenue("2026-01-01 00:00:00","2026-12-31 23:59:59");}),"revenue overflow rejected");
        check(rejected([&]{atomicWrite(dir/"new.bin",[](std::ostream& out){writeExact(out,{1});throw std::runtime_error("injected");});}),"failed first write rejected");
        check(!std::filesystem::exists(dir/"new.bin")&&!std::filesystem::exists(dir/"new.bin.tmp"),"failed first write creates no target and cleans temp");
#ifndef _WIN32
        if(::geteuid()!=0){
            auto protectedDir=dir/"readonly";std::filesystem::create_directory(protectedDir);raw(protectedDir/"source.bin",original);
            std::filesystem::permissions(protectedDir,std::filesystem::perms::owner_read|std::filesystem::perms::owner_exec);
            bool denied=rejected([&]{atomicWrite(protectedDir/"source.bin",[](std::ostream& out){writeExact(out,{1});});});
            std::filesystem::permissions(protectedDir,std::filesystem::perms::owner_all);
            check(denied&&bytes(protectedDir/"source.bin")==original,"real read only directory preserves source");
        }
#endif
        std::cout<<"TOTAL "<<checks<<" AUDIT PASS\n";
    }catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';std::filesystem::remove_all(dir);return 1;}
    std::filesystem::remove_all(dir);return 0;
}
