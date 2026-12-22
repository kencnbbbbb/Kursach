#include "process.hpp"
#include <openssl/evp.h>
#include <array>
#include <iomanip>
#include <sstream>

using namespace test;
static const std::string password = "Synthetic-test-only-2026";
static const std::string from = "2026-11-29 00:00:00", to = "2026-11-29 23:59:59";
static Lines login(const Lines& commands = {}) {
    auto result = append({"tester", password}, commands); result.push_back("0"); return result;
}
static Lines sale(int id, const std::string& product, const std::string& category,
                  int quantity, const std::string& price, const std::string& date = "2026-11-29 10:00:00") {
    return {"3", std::to_string(id), date, product, category, std::to_string(quantity), price, "2", "да"};
}
static std::string sha256(const fs::path& path) {
    const auto value = read(path); std::array<unsigned char, 32> bytes{}; std::size_t size = bytes.size();
    require(EVP_Q_digest(nullptr, "SHA256", nullptr, value.data(), value.size(), bytes.data(), &size) == 1,
            "Digest failed");
    std::ostringstream out;
    for (auto c : bytes) out << std::hex << std::setw(2) << std::setfill('0') << unsigned(c);
    return out.str();
}
static int tests(const Lines& args) {
    try {
        require(args.size() == 2 || (args.size() == 4 && args[2] == "--output"), "menu_tests APP [--output DIRECTORY]");
        Temp temp; Runner runner{fs::absolute(fs::u8path(args[1])), temp.path, {}};
        const auto directory = temp.path / "runtime";
        std::vector<Lines> results;
        const auto record = [&](const std::string& code, const std::string& goal, const std::string& inputs,
                                const std::string& steps, const std::string& expected, bool ok) {
            require(ok, code + ": " + goal + "\n" + runner.logs.back());
            results.push_back({code, goal, inputs, steps, expected, expected, "PASS"});
            std::cout << code << ": PASS — " << goal << '\n';
        };
        auto text = runner.run(directory, {"tester", password, password, "0"});
        record("К01", "Первый запуск", "Пустой каталог; синтетические логин и пароль", "Настроить логин, пароль, повтор; выйти",
               "Настройка завершена; доступа к данным до входа нет", has(text, "Учётные данные настроены") && fs::file_size(directory / "credentials.bin") == 92);
        text = runner.run(directory, {"tester", "wrong", "tester", "wrong", "tester", "wrong"}, 1);
        const auto good = runner.run(directory, login());
        record("К02", "Верная и неверная авторизация", "Три неверных пароля; затем верный", "Два отдельных запуска",
               "Неверный пароль отклонён; верный открывает меню", count(text, "Вход отклонён") == 3 && !has(text, "1 Создать файл") && has(good, "Вход выполнен"));
        const auto missing = runner.run(directory, login({"2"}));
        text = runner.run(directory, login({"1", "да", "2"}));
        record("К04", "Просмотр пустого файла", "Ноль записей", "Создать файл; просмотреть", "Нет записей", has(text, "Нет записей"));
        auto commands = append(append(sale(1, "Клавиатура", "Техника", 2, "1500.00"), sale(2, "Мышь", "Техника", 1, "700.00")), sale(3, "Блокнот", "Канцелярия", 2, "200.00"));
        commands.push_back("2"); text = runner.run(directory, login(commands));
        record("К03", "Создание и чтение продаж", "ID 1–3; 3000.00, 700.00, 400.00 руб.", "Пустой файл; три добавления; просмотр",
               "Три корректные продажи в бинарном файле", has(text, "Записей: 3") && fs::file_size(directory / "sales.bin") == 600);
        runner.run(directory, login({"4", "1", "4", "3", "да", "5", "3", "да"}));
        const auto before = read(directory / "sales.bin");
        text = runner.run(directory, login({"3", "/", "4", "1", "2", "Отменённый товар", "нет", "5", "2", "нет", "2"}));
        record("К05", "Изменение, удаление и отмена", "ID1: количество3; удалить ID3; отменить три операции", "Изменить; удалить; отменить добавление, изменение и удаление; просмотреть",
               "Две записи; ID1=4500.00; отмена не меняет байты", before == read(directory / "sales.bin") && has(text, "Записей: 2") && has(text, "4500.00") && count(text, "Операция отменена") == 3);
        text = runner.run(directory, login({"6", "1", "6", "999"}));
        record("К06", "Поиск по ключу", "ID1 и ID999", "Выполнить два поиска", "ID1 найден; ID999 отсутствует", has(text, "Клавиатура") && has(text, "Запись не найдена"));
        text = runner.run(directory, login({"9", "Техника", from, to, "да"}));
        record("К07", "Формирование второго файла", "Техника; 29.11.2026", "Отобрать по категории и периоду", "Второй файл создан; исходный не изменён", has(text, "Второй файл сформирован") && before == read(directory / "sales.bin"));
        text = runner.run(directory, login({"10"}));
        record("К08", "Повторное открытие второго файла", "selected.bin", "Новый процесс; просмотр второго файла", "Две продажи категории Техника", has(text, "Записей: 2") && has(text, "Мышь"));
        text = runner.run(directory, login({"7", "5", "1", "7", "5", "2", "8", "Техника", from, to, "1000.00"}));
        record("К09", "Сортировка и фильтрация", "Сумма; оба направления; Техника, сумма от1000", "Две сортировки; один фильтр", "Сортировка: 2,1 и 1,2; фильтр: только ID1",
               count(text, "Записей: 2") == 2 && count(text, "Записей: 1") == 1 && ids(text) == Lines({"2", "1", "1", "2", "1"}));
        auto badSale = sale(4, "Ошибка", "Техника", 1, "1.00", "2026-02-30 10:00:00"); badSale.pop_back();
        text = runner.run(directory, login(append({"99", "абв"}, badSale)));
        const auto occupied = directory / "selected.bin.tmp"; write(occupied, "occupied");
        const auto blocked = runner.run(directory, login({"9", "Техника", from, to, "да"})); fs::remove(occupied);
        record("К10", "Ошибки ввода и файлов", "Команды99 и абв; 30февраля; отсутствующий файл; занятый временный файл", "Ввести ошибки; попробовать просмотр до создания и запись при занятом tmp",
               "Понятные ошибки; процесс продолжает работу; исходный сохранён", count(text, "Ошибка:") >= 3 && has(missing, "Ошибка:") && has(blocked, "Временный файл занят") && before == read(directory / "sales.bin"));
        text = runner.run(directory, login({"2"}));
        record("К11", "Сохранение после перезапуска", "Ранее сохранённые ID1 и ID2", "Завершить и запустить повторно", "Вход и две записи доступны", has(text, "Вход выполнен") && has(text, "Записей: 2"));
        text = runner.run(directory, login({"13", from, to}));
        record("К12", "Выручка за период", "3×1500.00 + 1×700.00", "Рассчитать выручку 29.11.2026", "5200.00 руб.", has(text, "Проверенная выручка: 5200.00 руб."));
        text = runner.run(directory, login({"11", "1", "12"}));
        record("Б01", "Корректная целостность", "Две исходные транзакции", "Проверить ID1 и весь файл", "Целостность транзакции и файла подтверждена", has(text, "Целостность транзакции") && has(text, "Транзакций: 2"));
        const auto damaged = temp.path / "tampered"; fs::copy(directory, damaged, fs::copy_options::recursive);
        auto altered = read(damaged / "sales.bin"); altered[70] ^= 1; write(damaged / "sales.bin", altered);
        text = runner.run(damaged, login({"12", "2", "4", "1"}));
        record("Б02", "Изменение байта транзакции", "Копия sales.bin; byte70 XOR1", "Проверить; просмотреть; попробовать изменение", "Повреждение обнаружено; выдача и изменение записей заблокированы", count(text, "Нарушена целостность") == 3 && !has(text, "Записей: 2"));
        if (args.size() == 4) {
            const auto output = fs::absolute(fs::u8path(args[3])); fs::create_directories(output);
            write(output / "console.log", runner.transcript());
            const Lines headers{"code", "goal", "inputs", "steps", "expected", "actual", "status"};
            std::string jsonText = "[\n", csvText = "\xef\xbb\xbf";
            for (std::size_t i = 0; i < headers.size(); ++i) csvText += (i ? "," : "") + headers[i];
            csvText += '\n';
            for (std::size_t i = 0; i < results.size(); ++i) {
                jsonText += (i ? ",\n" : "") + std::string("  {");
                for (std::size_t j = 0; j < headers.size(); ++j) {
                    jsonText += (j ? ", " : "") + json(headers[j]) + ": " + json(results[i][j]);
                    csvText += (j ? "," : "") + csv(results[i][j]);
                }
                jsonText += '}'; csvText += '\n';
            }
            write(output / "results.json", jsonText + "\n]\n"); write(output / "results.csv", csvText);
            const auto data = output / fs::u8path("Контрольные данные"); fs::create_directories(data);
            for (const auto& name : {"sales.bin", "selected.bin"}) fs::copy_file(directory / name, data / name, fs::copy_options::overwrite_existing);
            fs::copy_file(damaged / "sales.bin", data / "damaged-sales.bin", fs::copy_options::overwrite_existing);
            std::string checksums = "{\n";
            for (const auto& name : {"sales.bin", "selected.bin", "damaged-sales.bin"})
                checksums += (checksums.size() > 2 ? ",\n" : "") + std::string("  ") + json(name) + ": " + json(sha256(data / name));
            write(output / "checksums.json", checksums + "\n}\n");
        }
        std::cout << "TOTAL " << results.size() << " PASS\n"; return 0;
    } catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
}
#ifdef _WIN32
int wmain(int argc, wchar_t** argv) { return tests(arguments(argc, argv)); }
#else
int main(int argc, char** argv) { return tests(arguments(argc, argv)); }
#endif
