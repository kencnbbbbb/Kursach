#pragma once
#include "storage.hpp"
#include "crypto.hpp"
#include <optional>

namespace sales {
class Store {
public:
    Store(std::filesystem::path file,const Digest& key,std::uint8_t kind=0);
    ~Store();
    Store(const Store&)=delete;
    Store& operator=(const Store&)=delete;
    void create();
    void scan(const Sink& sink) const;
    void add(const Sale& sale);
    void edit(std::uint64_t id, const Sale& replacement);
    void erase(std::uint64_t id);
    std::optional<Sale> find(std::uint64_t id) const;
    void select(const Store& destination, const std::string& category,
                const std::string& from, const std::string& to) const;
    std::uint64_t revenue(const std::string& from, const std::string& to) const;
private:
    std::filesystem::path file_;
    Digest key_;
    std::uint8_t kind_;
    void save(const Source& source) const;
};
void checkPeriod(const std::string& from, const std::string& to);
}
