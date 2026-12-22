#include "process.hpp"
#ifndef _WIN32
#include <poll.h>
#include <termios.h>
#ifdef __APPLE__
#include <util.h>
#else
#include <pty.h>
#endif
#endif
using namespace test;
static const std::string password = "Synthetic-audit-only-2026";
static const std::string start = "2026-01-01 00:00:00", end = "2026-12-31 23:59:59";
static Lines commands(const Lines& items = {}) {
    auto result = append({"auditor", password}, items); result.push_back("0"); return result;
}
static Lines fields(const std::string& id = "1", const std::string& name = "Исходный товар",
                    const std::string& category = "Техника", const std::string& quantity = "2",
                    const std::string& price = "1500.00", const std::string& date = "2026-11-29 10:00:00",
                    const std::string& payment = "2") {
    return {id, date, name, category, quantity, price, payment};
}
#ifndef _WIN32
static void terminalTest(const fs::path& app, const fs::path& directory) {
    int master = -1;
    const auto exe = app.string(), data = directory.string();
    const auto pid = ::forkpty(&master, nullptr, nullptr, nullptr);
    require(pid >= 0, "forkpty failed");
    if (pid == 0) { ::execl(exe.c_str(), exe.c_str(), "--data", data.c_str(), static_cast<char*>(nullptr)); ::_exit(127); }
    bool reaped = false;
    try {
        std::string transcript;
        const auto until = [&](const std::string& marker) {
            const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(20);
            while (!has(transcript, marker)) {
                require(std::chrono::steady_clock::now() < deadline, "PTY prompt timeout: " + marker);
                pollfd fd{master, POLLIN, 0};
                if (::poll(&fd, 1, 200) > 0) {
                    char buf[8192]; const auto size = ::read(master, buf, sizeof(buf));
                    require(size > 0, "PTY closed before prompt"); transcript.append(buf, static_cast<std::size_t>(size));
                }
            }
        };
        const auto send = [&](const std::string& text) {
            require(::write(master, text.data(), text.size()) == static_cast<ssize_t>(text.size()), "PTY write failed");
        };
        const auto echo = [&] { termios mode{}; require(::tcgetattr(master, &mode) == 0, "tcgetattr failed"); return (mode.c_lflag & ECHO) != 0; };
        until("Новый логин:"); send("auditor\n");
        until("Новый пароль:"); require(!echo(), "New password is echoed"); send(password + '\n');
        until("Повтор пароля:"); require(!echo(), "Repeated password is echoed"); send(password + '\n');
        until("Команда:"); require(echo(), "ECHO not restored"); require(!has(transcript, password), "Password leaked into PTY output");
        send("0\n");
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
        int status = 0;
        while (::waitpid(pid, &status, WNOHANG) == 0) {
            require(std::chrono::steady_clock::now() < deadline, "PTY exit timeout");
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
        reaped = true; require(WIFEXITED(status) && WEXITSTATUS(status) == 0, "PTY app failed");
    } catch (...) {
        if (!reaped) { ::kill(pid, SIGKILL); int status = 0; while (::waitpid(pid, &status, 0) < 0 && errno == EINTR) {} }
        ::close(master); throw;
    }
    ::close(master);
}
#endif
static int tests(const Lines& args) {
    try {
        require(args.size() == 3 || (args.size() == 5 && args[3] == "--output"), "audit_scenarios APP AUDIT_TESTS [--output DIRECTORY]");
        Temp temp; const auto root = temp.path;
        Runner runner{fs::absolute(fs::u8path(args[1])), root, {}};
        const auto core = fs::absolute(fs::u8path(args[2]));
        std::vector<Lines> results;
        const auto record = [&](const std::string& name, const std::string& detail, const std::string& status = "PASS") {
            results.push_back({name, status, detail}); std::cout << status << ' ' << name << ": " << detail << '\n';
        };
        const auto directory = root / fs::u8path("Каталог с пробелами 🧪");
        runner.run(directory, {"auditor", password, password, "0"});
        auto text = runner.run(directory, commands(append(append({"1", "да", "3"}, fields()), {"да", "2"})));
        require(ids(text) == Lines({"1"}) && fs::is_regular_file(directory / "credentials.bin"), "Unicode path failed");
        record("unicode_directory", "Настройка, повторный вход, добавление и чтение в каталоге с кириллицей, пробелами и emoji");
        text = runner.run(directory, commands({"4", "1", "1", "2026-11-28 12:34:56", "да", "4", "1", "2", "Изменённый товар", "да",
            "4", "1", "3", "Новая категория", "да", "4", "1", "4", "3", "да", "4", "1", "5", "123.45", "да", "4", "1", "6", "3", "да", "2"}));
        const std::string row = "1 | 2026-11-28 12:34:56 | Изменённый товар | Новая категория | 3 | 123.45 | 370.35 | перевод";
        require(has(text, row) && count(text, "Продажа изменена") == 6, "Edit fields failed\n" + text); record("all_edit_fields", row);
        const auto original = read(directory / "sales.bin");
        const auto values = fields("2");
        for (std::size_t i = 0; i < 8; ++i) {
            Lines prefix(values.begin(), values.begin() + static_cast<std::ptrdiff_t>(i));
            text = runner.run(directory, commands(append(append({"3"}, prefix), {"/"})));
            require(has(text, "Операция отменена") && read(directory / "sales.bin") == original, "Cancel add changed file");
        }
        record("cancel_every_add_prompt", "Все 8 точек отмены сохраняют исходный файл побайтно");
        for (const auto& items : std::vector<Lines>{{"4", "1", "/"}, {"4", "1", "2", "/"}, {"4", "1", "5", "10.00", "/"}, {"5", "1", "/"}}) {
            text = runner.run(directory, commands(items));
            require(has(text, "Операция отменена") && read(directory / "sales.bin") == original, "Cancel edit/delete changed file");
        }
        record("cancel_edit_delete", "Отмена выбора поля, значения, подтверждения изменения и удаления сохраняет байты");
        text = runner.run(directory, commands({std::string(513, 'x')}));
        require(has(text, "Слишком длинный ввод") && has(text, "Работа завершена"), "Oversized input failed");
        record("oversized_input", "513-байтовая строка отклонена, следующая команда 0 обработана");
        auto largeQuantity = fields("2", "Исходный товар", "Техника", "1000001"); largeQuantity.resize(5);
        auto largePrice = fields("2", "Исходный товар", "Техника", "2", "1000000000.01"); largePrice.resize(6);
        std::string longName; for (int i = 0; i < 32; ++i) longName += "Я";
        const std::vector<Lines> invalid{fields("0"), fields("2", "Исходный товар", "Техника", "0"), largeQuantity,
            fields("2", "Исходный товар", "Техника", "2", "0.00"), largePrice,
            fields("2", "Исходный товар", "Техника", "2", "1500.00", "2026-11-29 10:00:00", "4"),
            fields("2", "Исходный товар", "Техника", "2", "1500.00", "2100-02-29 00:00:00"), fields("2", longName)};
        for (const auto& item : invalid) {
            text = runner.run(directory, commands(append({"3"}, item)));
            require(has(text, "Ошибка:") && read(directory / "sales.bin") == original, "Invalid fields changed file");
        }
        record("invalid_fields", "Восемь недопустимых наборов отклонены; исходные байты сохранены");
        text = runner.run(directory, commands({"9", "Отсутствует", start, end, "да", "10"}));
        require(fs::file_size(directory / "selected.bin") == 72 && has(text, "Нет записей"), "Empty export failed");
        record("empty_export", "Пустой второй файл корректен, имеет 72 байта и повторно читается");
        const auto second = read(directory / "selected.bin"); const auto occupied = directory / "selected.bin.tmp";
        write(occupied, "UNFINISHED"); text = runner.run(directory, commands({"9", "", start, end, "да"}));
        require(has(text, "Временный файл занят") && read(occupied) == "UNFINISHED" && read(directory / "selected.bin") == second && read(directory / "sales.bin") == original,
                "Failed export changed files"); fs::remove(occupied);
        record("failed_export_preserves_both", "Занятый tmp не изменил ни исходный, ни ранее созданный второй файл");
        const auto credential = directory / "credentials.bin", saved = directory / "saved-credentials.bin";
        fs::rename(credential, saved); text = runner.run(directory, {}, 1);
        require(has(text, "Учётные данные утрачены") && !fs::exists(credential) && read(directory / "sales.bin") == original, "Missing credentials reset data"); fs::rename(saved, credential);
        record("missing_credentials", "Повторная настройка поверх существующих продаж запрещена");
        const auto credentialBytes = read(credential);
        for (const auto& extra : {std::string(1, '\0'), std::string("extra-data")}) {
            write(credential, credentialBytes + extra); text = runner.run(directory, {"auditor", password, "auditor", password, "auditor", password}, 1);
            require(!has(text, "1 Создать файл"), "Malformed credentials accepted"); write(credential, credentialBytes);
        }
        record("credential_trailing_bytes", "Учётные данные с лишними байтами не допускают вход");
        for (const auto& source : {std::string(), std::string("BAD"), original.substr(0, original.size() - 1), original + std::string(1, '\0')}) {
            write(directory / "sales.bin", source); text = runner.run(directory, commands({"2", "12", "13", start, end}));
            require(has(text, "Ошибка:") && !has(text, "Изменённый товар") && !has(text, "Проверенная выручка:") && read(directory / "sales.bin") == source, "Malformed file disclosed or changed data");
        }
        write(directory / "sales.bin", original); record("malformed_database_no_output", "Пустой, короткий, усечённый и дополненный файл не выдают продаж или выручку");
        text = runner.run(directory, {"auditor", password, "3", "2"});
        require(has(text, "Ввод завершён") && read(directory / "sales.bin") == original && !fs::exists(directory / "session.lock"), "EOF damaged file or leaked lock");
        record("eof_during_operation", "Конец ввода при добавлении сохраняет файл и освобождает блокировку");
        const auto maximum = root / "password-boundaries"; std::string longUser;
        for (int i = 0; i < 15; ++i) longUser += "ю";
        longUser += 'x'; const auto longPassword = std::string(128, 'P');
        runner.run(maximum, {longUser, longPassword, longPassword, "0"}); text = runner.run(maximum, {longUser, longPassword, "0"});
        require(has(text, "Вход выполнен"), "Maximum credentials rejected"); record("credential_maximum_boundaries", "Логин 31 байт UTF-8 и пароль 128 байт сохраняются и принимаются повторно");
        const auto minimum = root / "password-minimum", empty = root / "empty-stream"; const auto minPassword = std::string(12, 'P');
        runner.run(minimum, {"u", minPassword, minPassword, "0"});
        require(has(runner.run(minimum, {"u", minPassword, "0"}), "Вход выполнен"), "Minimum password rejected");
        record("credential_minimum_boundary", "Пароль ровно 12 байт принимается при повторном входе");
        text = runner.run(empty, {}); require(has(text, "Ввод завершён") && !fs::exists(empty / "session.lock"), "EOF setup leaked lock");
        record("eof_at_first_setup", "Пустой stdin корректно завершает первичную настройку");
        const auto live = root / "concurrent";
        {
            Process first(runner.app, {"--data", live.u8string()}, root / "live.log");
            first.send(input({"auditor", password, password})); first.until("Команда:");
            text = runner.run(live, {}, 1); require(has(text, "Каталог данных занят"), "Second process acquired lock");
            first.send("0\n"); first.closeInput(); require(first.wait() == 0, "First process failed"); runner.logs.push_back(first.output());
        }
        require(!fs::exists(live / "session.lock"), "Concurrent lock not released");
        record("two_process_lock", "Второй реальный процесс отказал; штатный выход первого снял блокировку");
        const auto crashDirectory = root / fs::u8path("Прерывание записи 🧪");
        fs::create_directory(crashDirectory);
        const auto crash = crashDirectory / "crash.bin"; write(crash, original);
        {
            Process child(core, {"--crash-write", crash.u8string()}, root / "crash.log"); child.closeInput();
            require(child.wait() == 73 && read(crash) == original && fs::exists(crashDirectory / "crash.bin.tmp"), "Crash changed original snapshot");
        }
        record("abrupt_exit_before_replace", "Принудительный _Exit(73) в середине записи оставил исходный снимок побайтно прежним");
#ifndef _WIN32
        const auto outside = root / "outside.bin"; write(outside, "OUTSIDE-MARKER");
        fs::remove(directory / "selected.bin"); fs::create_symlink(outside, directory / "selected.bin");
        text = runner.run(directory, commands({"9", "", start, end, "да"}));
        require(read(outside) == "OUTSIDE-MARKER" && has(text, "Символьная ссылка"), "Symlink output changed external file");
        record("symlink_output", "Второй файл-ссылка не изменил внешний файл");
        terminalTest(runner.app, root / "tty"); record("terminal_password_echo", "В реальном PTY пароль скрыт в обоих запросах; после входа ECHO восстановлен");
#else
        record("symlink_and_posix_tty", "POSIX-specific tests; Windows console requires separate interactive test", "SKIP");
#endif
        if (args.size() == 5) {
            const auto output = fs::absolute(fs::u8path(args[4])); fs::create_directories(output);
            std::string data = "[\n";
            for (std::size_t i = 0; i < results.size(); ++i)
                data += (i ? ",\n" : "") + std::string("  {\"name\": ") + json(results[i][0]) + ", \"status\": " + json(results[i][1]) + ", \"actual\": " + json(results[i][2]) + '}';
            write(output / "audit-scenarios.json", data + "\n]\n"); write(output / "audit-scenarios.log", runner.transcript());
        }
        std::size_t passed = 0; for (const auto& result : results) if (result[1] == "PASS") ++passed;
        std::cout << "TOTAL " << passed << " PROCESS AUDIT PASS\n"; return 0;
    } catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
}
#ifdef _WIN32
int wmain(int argc, wchar_t** argv) { return tests(arguments(argc, argv)); }
#else
int main(int argc, char** argv) { return tests(arguments(argc, argv)); }
#endif
