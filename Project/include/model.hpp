#pragma once
#include <cstdint>
#include <cstddef>
#include <string>

namespace sales {
struct Sale {
    std::uint64_t id{};
    std::string timestamp; // YYYY-MM-DD HH:MM:SS, местное время без часового пояса.
    std::string product;
    std::string category;
    std::uint32_t quantity{};
    std::uint64_t unitPrice{}; // Копейки, без вычислений с плавающей точкой.
    std::uint64_t total{};
    std::uint8_t payment{}; // 1 — наличные, 2 — карта, 3 — перевод.
};
constexpr std::uint64_t MaxPrice = 100000000000ULL;
constexpr std::uint32_t MaxQuantity = 1000000;
void validate(const Sale& sale);
bool validTimestamp(const std::string& value);
bool validText(const std::string& value, std::size_t maxBytes);
std::uint64_t number(const std::string& value, std::uint64_t maximum);
std::uint64_t money(const std::string& value);
std::string formatMoney(std::uint64_t value);
}
