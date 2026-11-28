#include "query.hpp"
#include <algorithm>
#include <stdexcept>

namespace sales {
void sorted(const Store& store,SortField field,bool descending,const Sink& sink) {
    if(field<SortField::Id||field>SortField::Total) throw std::runtime_error("Неизвестное поле сортировки");
    // Контейнер разрешён здесь: сортировка не изменяет исходный файл и не ищет ключ.
    std::vector<Sale> rows;
    store.scan([&](const Sale& s){rows.push_back(s);});
    std::sort(rows.begin(),rows.end(),[&](const Sale& a,const Sale& b){
        auto less=[&](const Sale& x,const Sale& y){
            switch(field) {
                case SortField::Timestamp: if(x.timestamp!=y.timestamp)return x.timestamp<y.timestamp;break;
                case SortField::Product: if(x.product!=y.product)return x.product<y.product;break;
                case SortField::Category: if(x.category!=y.category)return x.category<y.category;break;
                case SortField::Total: if(x.total!=y.total)return x.total<y.total;break;
                case SortField::Id: break;
            }
            return x.id<y.id;
        };
        return descending?less(b,a):less(a,b);
    });
    for(const auto& s:rows)sink(s);
}
void filtered(const Store& store,const std::string& category,const std::string& from,
              const std::string& to,std::uint64_t minimum,const Sink& sink) {
    checkPeriod(from,to);
    store.scan([&](const Sale& s){
        if((category.empty()||s.category==category)&&s.timestamp>=from&&s.timestamp<=to&&s.total>=minimum)sink(s);
    });
}
}
