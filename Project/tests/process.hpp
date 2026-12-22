#pragma once
// Test-only subprocess support. Uses native OS APIs; no shell or interpreter.
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>
#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#else
#include <cerrno>
#include <csignal>
#include <fcntl.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace test {
namespace fs = std::filesystem;
using Lines = std::vector<std::string>;
inline void require(bool ok, const std::string& message) {
    if (!ok) throw std::runtime_error(message);
}
inline std::string read(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    require(bool(in), "Cannot read " + path.u8string());
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}
inline void write(const fs::path& path, const std::string& value) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out.write(value.data(), static_cast<std::streamsize>(value.size()));
    require(bool(out), "Cannot write " + path.u8string());
}
inline bool has(const std::string& text, const std::string& part) {
    return text.find(part) != std::string::npos;
}
inline std::size_t count(const std::string& text, const std::string& part) {
    std::size_t result = 0, pos = 0;
    while ((pos = text.find(part, pos)) != std::string::npos) { ++result; pos += part.size(); }
    return result;
}
inline Lines append(Lines a, const Lines& b) { a.insert(a.end(), b.begin(), b.end()); return a; }
inline std::string input(const Lines& lines) {
    std::string result;
    for (const auto& line : lines) result += line + '\n';
    return result;
}
inline Lines ids(const std::string& text) {
    Lines result;
    std::size_t start = 0;
    while (start < text.size()) {
        const auto end = text.find('\n', start), pipe = text.find(" | ", start);
        if (pipe != std::string::npos && (end == std::string::npos || pipe < end)) {
            const auto prefix = text.substr(start, pipe - start);
            if (!prefix.empty() && prefix.find_first_not_of("0123456789") == std::string::npos)
                result.push_back(prefix);
        }
        if (end == std::string::npos) break;
        start = end + 1;
    }
    return result;
}
inline std::string json(const std::string& value) {
    const char* hex = "0123456789abcdef";
    std::string result = "\"";
    for (char raw : value) {
        const auto c = static_cast<unsigned char>(raw);
        if (c == '"' || c == '\\') { result += '\\'; result += static_cast<char>(c); }
        else if (c < 32) { result += "\\u00"; result += hex[c >> 4]; result += hex[c & 15]; }
        else result += static_cast<char>(c);
    }
    return result + '"';
}
inline std::string csv(const std::string& value) {
    std::string result = "\"";
    for (char c : value) { result += c; if (c == '"') result += '"'; }
    return result + '"';
}
struct Temp {
    fs::path path;
    Temp() {
        const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
        for (int i = 0; i < 100; ++i) {
            path = fs::temp_directory_path() / ("secure-sales-tests-" + std::to_string(stamp) + '-' + std::to_string(i));
            if (fs::create_directory(path)) return;
        }
        throw std::runtime_error("Cannot create test directory");
    }
    ~Temp() { std::error_code ec; fs::remove_all(path, ec); }
};

class Process {
    fs::path log_;
    bool running_ = false;
    int status_ = 0;
#ifdef _WIN32
    HANDLE process_ = nullptr, stdin_ = nullptr;
    static std::wstring quote(const std::wstring& value) {
        std::wstring out = L"\"";
        std::size_t slashes = 0;
        for (wchar_t c : value) {
            if (c == L'\\') { ++slashes; continue; }
            out.append(slashes * (c == L'"' ? 2 : 1), L'\\'); slashes = 0;
            if (c == L'"') out += L'\\';
            out += c;
        }
        out.append(slashes * 2, L'\\'); return out + L'"';
    }
#else
    pid_t pid_ = -1;
    int stdin_ = -1;
#endif
public:
    Process(const fs::path& exe, const Lines& arguments, const fs::path& log) : log_(log) {
#ifdef _WIN32
        SECURITY_ATTRIBUTES sa{sizeof(SECURITY_ATTRIBUTES), nullptr, TRUE};
        HANDLE childIn = nullptr;
        require(CreatePipe(&childIn, &stdin_, &sa, 0) != 0, "CreatePipe failed");
        SetHandleInformation(stdin_, HANDLE_FLAG_INHERIT, 0);
        HANDLE out = CreateFileW(log.c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                 &sa, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (out == INVALID_HANDLE_VALUE) { CloseHandle(childIn); closeInput(); throw std::runtime_error("CreateFile failed"); }
        STARTUPINFOW si{}; si.cb = sizeof(si); si.dwFlags = STARTF_USESTDHANDLES;
        si.hStdInput = childIn; si.hStdOutput = out; si.hStdError = out;
        PROCESS_INFORMATION pi{};
        auto command = quote(exe.wstring());
        for (const auto& arg : arguments) command += L" " + quote(fs::u8path(arg).wstring());
        const bool ok = CreateProcessW(exe.c_str(), command.data(), nullptr, nullptr, TRUE, 0,
                                       nullptr, nullptr, &si, &pi) != 0;
        CloseHandle(childIn); CloseHandle(out);
        if (!ok) { closeInput(); throw std::runtime_error("CreateProcess failed"); }
        CloseHandle(pi.hThread); process_ = pi.hProcess;
#else
        std::signal(SIGPIPE, SIG_IGN);
        int pipefd[2]; require(::pipe(pipefd) == 0, "pipe failed");
        ::fcntl(pipefd[0], F_SETFD, FD_CLOEXEC);
        ::fcntl(pipefd[1], F_SETFD, FD_CLOEXEC);
        const int out = ::open(log.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0600);
        if (out < 0) { ::close(pipefd[0]); ::close(pipefd[1]); throw std::runtime_error("open failed"); }
        Lines owned{exe.string()}; owned.insert(owned.end(), arguments.begin(), arguments.end());
        std::vector<char*> argv;
        for (auto& arg : owned) argv.push_back(arg.data());
        argv.push_back(nullptr);
        pid_ = ::fork();
        if (pid_ == 0) {
            ::dup2(pipefd[0], STDIN_FILENO); ::dup2(out, STDOUT_FILENO); ::dup2(out, STDERR_FILENO);
            ::close(pipefd[0]); ::close(pipefd[1]); ::close(out);
            ::execv(exe.c_str(), argv.data()); ::_exit(127);
        }
        ::close(pipefd[0]); ::close(out);
        if (pid_ < 0) { ::close(pipefd[1]); throw std::runtime_error("fork failed"); }
        stdin_ = pipefd[1];
#endif
        running_ = true;
    }
    Process(const Process&) = delete;
    Process& operator=(const Process&) = delete;
    void send(const std::string& text) {
        std::size_t sent = 0;
        while (sent < text.size()) {
#ifdef _WIN32
            DWORD size = 0;
            if (!WriteFile(stdin_, text.data() + sent, static_cast<DWORD>(text.size() - sent), &size, nullptr)) {
                if (GetLastError() == ERROR_BROKEN_PIPE) return;
                throw std::runtime_error("WriteFile failed");
            }
            require(size != 0, "Empty pipe write"); sent += size;
#else
            const auto size = ::write(stdin_, text.data() + sent, text.size() - sent);
            if (size < 0 && errno == EINTR) continue;
            if (size < 0 && errno == EPIPE) return;
            require(size > 0, "pipe write failed"); sent += static_cast<std::size_t>(size);
#endif
        }
    }
    void closeInput() {
#ifdef _WIN32
        if (stdin_) { CloseHandle(stdin_); stdin_ = nullptr; }
#else
        if (stdin_ >= 0) { ::close(stdin_); stdin_ = -1; }
#endif
    }
    std::string output() const { return read(log_); }
    void until(const std::string& marker) const {
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(20);
        while (!has(output(), marker)) {
            require(std::chrono::steady_clock::now() < deadline, "Prompt timeout: " + marker + "\n" + output());
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
    }
    int wait() {
        if (!running_) return status_;
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(30);
        for (;;) {
#ifdef _WIN32
            if (WaitForSingleObject(process_, 20) == WAIT_OBJECT_0) {
                DWORD code = 1; GetExitCodeProcess(process_, &code); status_ = static_cast<int>(code); break;
            }
#else
            int result = 0;
            const auto done = ::waitpid(pid_, &result, WNOHANG);
            if (done == pid_) { status_ = WIFEXITED(result) ? WEXITSTATUS(result) : 128 + WTERMSIG(result); break; }
            require(done >= 0 || errno == EINTR, "waitpid failed");
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
#endif
            require(std::chrono::steady_clock::now() < deadline, "Process timeout\n" + output());
        }
        running_ = false; return status_;
    }
    ~Process() {
        closeInput();
        if (running_) {
#ifdef _WIN32
            TerminateProcess(process_, 1); WaitForSingleObject(process_, 5000);
#else
            ::kill(pid_, SIGKILL); int status = 0; while (::waitpid(pid_, &status, 0) < 0 && errno == EINTR) {}
#endif
        }
#ifdef _WIN32
        if (process_) CloseHandle(process_);
#endif
    }
};
struct Runner {
    fs::path app, root;
    Lines logs;
    std::string run(const fs::path& directory, const Lines& lines, int expected = 0) {
        Process child(app, {"--data", directory.u8string()}, root / ("run-" + std::to_string(logs.size()) + ".log"));
        child.send(input(lines)); child.closeInput();
        const auto status = child.wait(), expectedStatus = expected;
        const auto text = child.output(); logs.push_back(text);
        require(status == expectedStatus, "Unexpected exit " + std::to_string(status) + "\n" + text);
        return text;
    }
    std::string transcript() const {
        std::string result;
        for (std::size_t i = 0; i < logs.size(); ++i)
            result += "=== RUN " + std::to_string(i + 1) + " ===\n" + logs[i] + "\n\n";
        return result;
    }
};
inline Lines arguments(int argc,
#ifdef _WIN32
                       wchar_t** argv
#else
                       char** argv
#endif
) {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
#endif
    Lines result;
    for (int i = 0; i < argc; ++i) result.push_back(fs::path(argv[i]).u8string());
    return result;
}
}
