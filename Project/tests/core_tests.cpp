#include "auth.hpp"
#include "integrity.hpp"
#include "query.hpp"
#include <algorithm>
#include <chrono>
#include <fstream>
#include <iostream>
#include <stdexcept>

using namespace sales;
static unsigned checks=0;
static void require(bool value,const std::string& name){if(!value)throw std::runtime_error(name);++checks;std::cout<<"PASS "<<name<<'\n';}
template<class F> static void rejects(F f,const std::string& name){bool rejected=false;try{f();}catch(const std::exception&){rejected=true;}require(rejected,name);}
static Bytes bytes(const std::filesystem::path& p){std::ifstream in(p,std::ios::binary);return Bytes(std::istreambuf_iterator<char>(in),{});}
static void raw(const std::filesystem::path& p,const Bytes& b){std::ofstream out(p,std::ios::binary);writeExact(out,b);}
static std::size_t count(const Store& s){std::size_t n=0;s.scan([&](const Sale&){++n;});return n;}
static Sale sample(std::uint64_t id=1){return {id,"2026-11-29 10:00:00","Клавиатура","Техника",2,150000,300000,2};}
int main(int argc,char** argv){
    auto dir=std::filesystem::temp_directory_path()/std::filesystem::path("secure-sales-test-"+std::to_string(std::chrono::high_resolution_clock::now().time_since_epoch().count()));
    try{
        std::filesystem::create_directories(dir);DirectoryLock lock(dir);
        rejects([&]{DirectoryLock other(dir);},"single process lock");
        const std::string testPassword="Synthetic-test-only-2026";
        auto key=setup(dir/"credentials.bin","tester",testPassword);
        auto next=login(dir/"credentials.bin","tester",testPassword);require(equal(key.bytes,next.bytes),"correct login");
        rejects([&]{login(dir/"credentials.bin","tester","incorrect");},"wrong password");
        rejects([&]{login(dir/"credentials.bin","other",testPassword);},"wrong username");
        rejects([&]{setup(dir/"credentials.bin","tester",testPassword);},"credential overwrite refused");
        auto salt2=setup(dir/"other.bin","tester",testPassword);require(!equal(key.bytes,salt2.bytes),"random independent salt");
        auto auth=bytes(dir/"credentials.bin");auth[24]=0;raw(dir/"invalid.bin",auth);
        rejects([&]{login(dir/"invalid.bin","tester",testPassword);},"invalid KDF parameters");
        auth=bytes(dir/"credentials.bin");auto passBytes=Bytes(testPassword.begin(),testPassword.end());
        require(std::search(auth.begin(),auth.end(),passBytes.begin(),passBytes.end())==auth.end(),"no plaintext password in credential file");
        rejects([&]{setup(dir/"short.bin","tester","short");},"short password rejected");
        Digest vectorKey{};std::fill(vectorKey.begin(),vectorKey.begin()+20,0x0b);
        // RFC 4231 test case 1 uses 20-byte key. Zero padding to the SHA256 block is equivalent.
        auto tag=hmac(vectorKey,{'H','i',' ','T','h','e','r','e'});
        const unsigned char expected[]={0xb0,0x34,0x4c,0x61,0xd8,0xdb,0x38,0x53,0x5c,0xa8,0xaf,0xce,0xaf,0x0b,0xf1,0x2b,0x88,0x1d,0xc2,0x00,0xc9,0x83,0x3d,0xa7,0x26,0xe9,0x37,0x6c,0x2e,0x32,0xcf,0xf7};
        require(std::equal(tag.begin(),tag.end(),expected),"HMAC RFC4231 known answer");
        require(validTimestamp("2024-02-29 23:59:59")&&!validTimestamp("2026-02-29 10:00:00")&&!validTimestamp("2026-11-29 24:00:00"),"calendar validation");
        require(money("12.3")==1230&&money("0.01")==1,"exact cents");
        rejects([&]{money("1.001");},"extra decimals rejected");
        rejects([&]{money("1000000000.01");},"price overflow rejected");
        rejects([&]{number("18446744073709551616",UINT64_MAX);},"integer overflow rejected");
        auto a=sample();require(encode(a).size()==144&&encode(decode(encode(a)))==encode(a),"portable codec round trip");
        auto invalid=a;invalid.product="bad\x1b";rejects([&]{encode(invalid);},"terminal control rejected");
        invalid=a;invalid.category=std::string("\xc0\xaf",2);rejects([&]{encode(invalid);},"invalid UTF8 rejected");
        invalid=a;invalid.total=1;rejects([&]{encode(invalid);},"wrong total rejected");
        Store store(dir/"sales.bin",key.bytes),second(dir/"selected.bin",key.bytes,1);
        rejects([&]{count(store);},"missing data file");store.create();require(count(store)==0,"empty file");
        rejects([&]{store.create();},"existing file not truncated");store.add(a);auto b=sample(2);b.product="Мышь";b.quantity=1;b.unitPrice=70000;b.total=70000;store.add(b);
        auto c=sample(3);c.product="Блокнот";c.category="Канцелярия";c.unitPrice=20000;c.total=40000;store.add(c);
        require(count(store)==3,"add records");auto original=bytes(dir/"sales.bin");
        rejects([&]{store.add(a);},"duplicate ID");require(bytes(dir/"sales.bin")==original,"failed add preserves bytes");
        require(store.find(2)->product=="Мышь"&&!store.find(999),"existing and missing key");
        auto edited=a;edited.quantity=3;edited.total=450000;store.edit(1,edited);
        require(store.find(1)->total==450000&&encode(*store.find(2))==encode(b),"edit one record only");
        store.erase(3);require(count(store)==2&&!store.find(3),"erase chosen record");
        rejects([&]{store.erase(99);},"erase absent key");
        const std::string from="2026-11-29 00:00:00",to="2026-11-29 23:59:59";
        require(store.revenue(from,to)==520000,"revenue 5200.00");
        require(store.revenue("2025-01-01 00:00:00","2025-12-31 23:59:59")==0,"empty period revenue");
        rejects([&]{store.revenue(to,from);},"reversed period");
        original=bytes(dir/"sales.bin");store.select(second,"Техника",from,to);
        require(count(second)==2&&bytes(dir/"sales.bin")==original,"export preserves source");
        Store wrongKind(dir/"selected.bin",key.bytes);rejects([&]{count(wrongKind);},"file role authenticated");
        std::vector<std::uint64_t> ids;
        sorted(store,SortField::Total,true,[&](const Sale& s){ids.push_back(s.id);});require(ids==std::vector<std::uint64_t>{1,2},"descending sort");
        ids.clear();sorted(store,SortField::Total,false,[&](const Sale& s){ids.push_back(s.id);});require(ids==std::vector<std::uint64_t>{2,1},"ascending sort");
        for(int i=1;i<=5;++i){std::size_t n=0;sorted(store,static_cast<SortField>(i),false,[&](const Sale&){++n;});require(n==2,"sort field "+std::to_string(i));}
        ids.clear();filtered(store,"Техника",from,to,100000,[&](const Sale& s){ids.push_back(s.id);});require(ids==std::vector<std::uint64_t>{1},"stream filter");
        rejects([&]{atomicWrite(dir/"sales.bin",[&](std::ostream& out){writeExact(out,{1,2,3});throw std::runtime_error("simulated IO failure");});},"injected write failure");
        require(bytes(dir/"sales.bin")==original&&!std::filesystem::exists(dir/"sales.bin.tmp"),"write failure preserves source and cleans temp");
        raw(dir/"sales.bin.tmp",{1});rejects([&]{store.add(sample(4));},"stale temp blocks mutation");std::filesystem::remove(dir/"sales.bin.tmp");
        require(bytes(dir/"sales.bin")==original,"stale temp preserves source");
        for(unsigned mode=0;mode<7;++mode){
            Bytes corrupt=original;
            if(mode==0)corrupt[40+30]^=1;
            if(mode==1)corrupt.back()^=1;
            if(mode==2)corrupt.resize(corrupt.size()-1);
            if(mode==3)corrupt.push_back(0);
            if(mode==4){for(std::size_t i=0;i<SignedRecordSize;++i)std::swap(corrupt[40+i],corrupt[40+SignedRecordSize+i]);}
            if(mode==5)corrupt[16]=0xff;
            if(mode==6){corrupt.erase(corrupt.begin()+40,corrupt.begin()+40+SignedRecordSize);corrupt[16]=1;}
            raw(dir/"damaged.bin",corrupt);Store damaged(dir/"damaged.bin",key.bytes);unsigned emitted=0;
            rejects([&]{damaged.scan([&](const Sale&){++emitted;});},"tampering mode "+std::to_string(mode));require(emitted==0,"reject before output "+std::to_string(mode));
            rejects([&]{damaged.add(sample(10));},"refuse mutation of corrupt file "+std::to_string(mode));
        }
        Store wrongKey(dir/"sales.bin",salt2.bytes);rejects([&]{count(wrongKey);},"wrong data key");
        Store reopened(dir/"sales.bin",next.bytes);require(count(reopened)==2,"reopen persisted snapshot");
        if(argc==3&&std::string(argv[1])=="--fixtures"){
            auto target=std::filesystem::u8path(argv[2]);std::filesystem::create_directories(target);
            Bytes fixture={'S','D','E','M','O','0','0','1'};putNumber(fixture,3,8);
            for(const auto& sale:{a,b,c}){auto record=encode(sale);fixture.insert(fixture.end(),record.begin(),record.end());}
            raw(target/"demo-records.bin",fixture);
        }
        std::cout<<"TOTAL "<<checks<<" PASS\n";
    }catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';std::filesystem::remove_all(dir);return 1;}
    std::filesystem::remove_all(dir);return 0;
}
