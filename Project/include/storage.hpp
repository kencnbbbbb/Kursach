#pragma once
#include "model.hpp"
#include <array>
#include <filesystem>
#include <functional>
#include <istream>
#include <ostream>
#include <vector>

namespace sales {
using Bytes = std::vector<unsigned char>;
using Sink = std::function<void(const Sale&)>;
using Source = std::function<void(const Sink&)>;
constexpr std::size_t PayloadSize = 144;
Bytes encode(const Sale& sale);
Sale decode(const Bytes& bytes);
void putNumber(Bytes& bytes, std::uint64_t value, unsigned width);
std::uint64_t getNumber(const Bytes& bytes, std::size_t& offset, unsigned width);
Bytes readExact(std::istream& input, std::size_t size);
void writeExact(std::ostream& output, const Bytes& bytes);
// Временный файл создаётся исключительно, синхронизируется и заменяет исходный.
void atomicWrite(const std::filesystem::path& target,
                 const std::function<void(std::ostream&)>& writer);
}
