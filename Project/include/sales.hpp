#pragma once
#include "storage.hpp"
#include <optional>

namespace sales {
using Sink = std::function<void(const Sale&)>;
using Source = std::function<void(const Sink&)>;
class Store {
public:
    explicit Store(std::filesystem::path file);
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
    void save(const Source& source) const;
};
void checkPeriod(const std::string& from, const std::string& to);
}
