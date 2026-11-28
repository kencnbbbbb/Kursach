#pragma once
#include "crypto.hpp"

namespace sales {
constexpr unsigned Iterations=600000;
Secret setup(const std::filesystem::path& file,const std::string& user,const std::string& password);
Secret login(const std::filesystem::path& file,const std::string& user,const std::string& password);
class DirectoryLock {
public:
    explicit DirectoryLock(const std::filesystem::path& directory);
    ~DirectoryLock();
    DirectoryLock(const DirectoryLock&)=delete;
    DirectoryLock& operator=(const DirectoryLock&)=delete;
private:
    std::filesystem::path path_;
};
}
