#pragma once
#include "sales.hpp"

namespace sales {
enum class SortField {Id=1,Timestamp,Product,Category,Total};
void sorted(const Store& store,SortField field,bool descending,const Sink& sink);
void filtered(const Store& store,const std::string& category,const std::string& from,
              const std::string& to,std::uint64_t minimum,const Sink& sink);
}
