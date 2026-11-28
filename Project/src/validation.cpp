#include "model.hpp"
#include <algorithm>
#include <iomanip>
#include <sstream>
#include <stdexcept>

namespace sales {
std::uint64_t number(const std::string& s, std::uint64_t maximum) {
    if (s.empty()) throw std::runtime_error("Ожидается целое неотрицательное число");
    std::uint64_t result = 0;
    for (char raw : s) {
        auto c=static_cast<unsigned char>(raw);
        if (c < '0' || c > '9' || result > maximum / 10 ||
            (result == maximum / 10 && static_cast<unsigned>(c - '0') > maximum % 10))
            throw std::runtime_error("Число вне допустимого диапазона");
        result = result * 10 + static_cast<unsigned>(c - '0');
    }
    return result;
}
std::uint64_t money(const std::string& s) {
    const auto dot = s.find('.');
    auto rubles = number(s.substr(0, dot), MaxPrice / 100);
    std::uint64_t cents = 0;
    if (dot != std::string::npos) {
        auto tail = s.substr(dot + 1);
        if (tail.empty() || tail.size() > 2) throw std::runtime_error("Цена: рубли и до двух цифр копеек");
        cents = number(tail, 99) * (tail.size() == 1 ? 10 : 1);
    }
    if (rubles * 100 + cents > MaxPrice) throw std::runtime_error("Цена слишком велика");
    return rubles * 100 + cents;
}
std::string formatMoney(std::uint64_t v) {
    std::ostringstream out;
    out << v / 100 << '.' << std::setw(2) << std::setfill('0') << v % 100;
    return out.str();
}
bool validText(const std::string& s, std::size_t maxBytes) {
    if (s.empty() || s.size() > maxBytes || s.front() == ' ' || s.back() == ' ') return false;
    // Отбрасываем управляющие символы, некорректный UTF-8, суррогаты и overlong.
    for (std::size_t i = 0; i < s.size();) {
        auto c = static_cast<unsigned char>(s[i++]);
        if (c < 128) { if (c < 32 || c == 127) return false; continue; }
        unsigned count; std::uint32_t code;
        if (c >= 0xc2 && c <= 0xdf) { count = 1; code = c & 31U; }
        else if (c >= 0xe0 && c <= 0xef) { count = 2; code = c & 15U; }
        else if (c >= 0xf0 && c <= 0xf4) { count = 3; code = c & 7U; }
        else return false;
        if (i + count > s.size()) return false;
        for (unsigned k = 0; k < count; ++k) {
            auto next = static_cast<unsigned char>(s[i++]);
            if ((next & 0xc0U) != 0x80U) return false;
            code = (code << 6U) | (next & 63U);
        }
        if ((count == 2 && code < 0x800) || (count == 3 && code < 0x10000) ||
            code > 0x10ffff || (code >= 0xd800 && code <= 0xdfff) ||
            (code >= 0x80 && code <= 0x9f) || (code >= 0x2028 && code <= 0x202e) ||
            (code >= 0x2066 && code <= 0x2069)) return false;
    }
    return true;
}
bool validTimestamp(const std::string& s) {
    if (s.size() != 19 || s[4] != '-' || s[7] != '-' || s[10] != ' ' || s[13] != ':' || s[16] != ':') return false;
    try {
        auto y = number(s.substr(0,4),9999), m = number(s.substr(5,2),12), d = number(s.substr(8,2),31);
        if (y < 1970 || !m || !d) return false;
        const unsigned days[] = {31,28,31,30,31,30,31,31,30,31,30,31};
        auto limit = days[m-1] + ((m == 2 && y % 4 == 0 && (y % 100 != 0 || y % 400 == 0)) ? 1U : 0U);
        return d <= limit && number(s.substr(11,2),23) <= 23 &&
               number(s.substr(14,2),59) <= 59 && number(s.substr(17,2),59) <= 59;
    } catch (...) { return false; }
}
void validate(const Sale& s) {
    if (!s.id || !validTimestamp(s.timestamp) || !validText(s.product,63) || !validText(s.category,31) ||
        !s.quantity || s.quantity > MaxQuantity || !s.unitPrice || s.unitPrice > MaxPrice ||
        s.total != s.unitPrice * s.quantity || s.payment < 1 || s.payment > 3)
        throw std::runtime_error("Недопустимые поля продажи или неверная итоговая сумма");
}
}
