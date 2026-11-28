#pragma once
#include "crypto.hpp"

namespace sales {
constexpr std::size_t HeaderSize=40;
constexpr std::size_t SignedRecordSize=PayloadSize+32;
void writeSigned(const std::filesystem::path& file,const Digest& key,std::uint8_t kind,const Source& source);
void readVerified(const std::filesystem::path& file,const Digest& key,std::uint8_t kind,const Sink& sink);
}
